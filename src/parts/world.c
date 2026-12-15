/*
 * The Rover: a small two-wheel robot in a walled arena.
 *
 * It is not a chip. It closes the loop between other parts on the board:
 * it reads the wheel speeds from a DRV8833 motor driver part, moves the
 * robot, and feeds the result back into an HC-SR04 part (distance to the
 * nearest wall ahead) and a BNO055 part (heading and turn rate). A control
 * program on QNX then drives a robot that does not exist, through the same
 * drivers it would use on a real one.
 *
 * Board file:  rover name=rover motors=<part> sonar=<part> imu=<part>
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gb.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define TICK_NS 20000000ULL     /* 50 Hz physics */
#define TRAIL 96
#define MAX_BOXES 8

void gb_drv8833_speeds(gb_part_t *p, double *a, double *b);

typedef struct { double x, y, w, h; } box_t;

typedef struct {
    double x, y, th;            /* metres, radians (counter-clockwise, 0 = +x) */
    double start_x, start_y, start_th;
    double arena_w, arena_h;
    double radius, wheel_base, v_max;
    double left_sign;           /* -1 when the left motor is mounted mirrored */
    box_t  box[MAX_BOXES];
    int    nbox;
    double range;               /* metres from the sensor to the obstacle ahead */
    double odometer;
    double omega;
    int    collisions, touching;
    uint64_t last_ns;
    double trail[TRAIL][2];
    int    trail_n, trail_head;
} rover_t;

static void rover_reset(rover_t *s)
{
    s->x = s->start_x; s->y = s->start_y; s->th = s->start_th;
    s->odometer = 0; s->collisions = 0; s->touching = 0; s->trail_n = s->trail_head = 0; s->omega = 0;
}

static int hits(const rover_t *s, double x, double y)
{
    double r = s->radius;
    if (x < r || y < r || x > s->arena_w - r || y > s->arena_h - r) return 1;
    for (int i = 0; i < s->nbox; i++) {
        const box_t *b = &s->box[i];
        double cx = fmax(b->x, fmin(x, b->x + b->w)), cy = fmax(b->y, fmin(y, b->y + b->h));
        if ((x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r) return 1;
    }
    return 0;
}

/* Distance along a ray to an axis-aligned box (slab method), or -1 for a miss. */
static double ray_box(double ox, double oy, double dx, double dy, const box_t *b)
{
    double tmin = 0, tmax = 1e9;
    const double o[2] = { ox, oy }, d[2] = { dx, dy }, lo[2] = { b->x, b->y }, hi[2] = { b->x + b->w, b->y + b->h };
    for (int k = 0; k < 2; k++) {
        if (fabs(d[k]) < 1e-12) {
            if (o[k] < lo[k] || o[k] > hi[k]) return -1;
            continue;
        }
        double t1 = (lo[k] - o[k]) / d[k], t2 = (hi[k] - o[k]) / d[k];
        if (t1 > t2) { double t = t1; t1 = t2; t2 = t; }
        if (t1 > tmin) tmin = t1;
        if (t2 < tmax) tmax = t2;
        if (tmin > tmax) return -1;
    }
    return tmin;
}

static double ray(const rover_t *s, double th)
{
    double dx = cos(th), dy = sin(th), best = 1e9;
    /* Arena walls: leaving the inside of the big box. */
    if (dx > 1e-12) best = fmin(best, (s->arena_w - s->x) / dx);
    if (dx < -1e-12) best = fmin(best, -s->x / dx);
    if (dy > 1e-12) best = fmin(best, (s->arena_h - s->y) / dy);
    if (dy < -1e-12) best = fmin(best, -s->y / dy);
    for (int i = 0; i < s->nbox; i++) {
        double t = ray_box(s->x, s->y, dx, dy, &s->box[i]);
        if (t >= 0 && t < best) best = t;
    }
    return best;
}

/* Distance from the robot's nose to the nearest thing in the sonar beam.
 * An HC-SR04 hears echoes from a cone about 30 degrees wide, so it reports
 * the nearest object anywhere in that cone, not only dead ahead. */
double gb_rover_raycast(const void *state)
{
    const rover_t *s = state;
    double best = 1e9;
    for (int k = -3; k <= 3; k++) best = fmin(best, ray(s, s->th + k * 5.0 * PI / 180.0));
    best -= s->radius;
    return best < 0 ? 0 : best;
}

static void feed_sensors(gb_part_t *p)
{
    rover_t *s = p->state;
    s->range = gb_rover_raycast(s);
    gb_part_t *sonar = gb_part_find(p->board, gb_cfg(p, "sonar", ""));
    if (sonar && sonar->ops->set && sonar->fault != GB_FAULT_UNPLUGGED) sonar->ops->set(sonar, "distance", s->range * 100.0);
    gb_part_t *imu = gb_part_find(p->board, gb_cfg(p, "imu", ""));
    if (imu && imu->ops->set && imu->fault != GB_FAULT_UNPLUGGED) {
        /* Compass heading grows clockwise; the maths angle grows counter-clockwise. */
        imu->ops->set(imu, "heading", fmod(-s->th * 180.0 / PI + 3600.0, 360.0));
        imu->ops->set(imu, "gz", -s->omega * 180.0 / PI);
    }
}

void gb_rover_step(gb_part_t *p, double dt)
{
    rover_t *s = p->state;
    double a = 0, b = 0;
    gb_part_t *mot = gb_part_find(p->board, gb_cfg(p, "motors", ""));
    if (mot && mot->fault != GB_FAULT_UNPLUGGED) gb_drv8833_speeds(mot, &a, &b);
    double vr = a * s->v_max, vl = s->left_sign * b * s->v_max;
    double v = (vr + vl) / 2.0;
    s->omega = (vr - vl) / s->wheel_base;
    s->th += s->omega * dt;
    double nx = s->x + v * cos(s->th) * dt, ny = s->y + v * sin(s->th) * dt;
    if (hits(s, nx, ny)) {
        if (!s->touching) { s->collisions++; gb_log(p->board, "%s: bumped into something", p->name); }
        s->touching = 1;
    } else {
        s->touching = 0;
        s->odometer += fabs(v) * dt;
        s->x = nx; s->y = ny;
    }
    int last = (s->trail_head + TRAIL - 1) % TRAIL;
    if (!s->trail_n || hypot(s->trail[last][0] - s->x, s->trail[last][1] - s->y) > 0.04) {
        s->trail[s->trail_head][0] = s->x; s->trail[s->trail_head][1] = s->y;
        s->trail_head = (s->trail_head + 1) % TRAIL;
        if (s->trail_n < TRAIL) s->trail_n++;
    }
    feed_sensors(p);
    if (v != 0 || s->omega != 0) gb_touch(p->board);
}

static int rover_init(gb_part_t *p)
{
    rover_t *s = p->state = calloc(1, sizeof *s);
    if (!s) return -1;
    s->arena_w = gb_cfg_num(p, "width", 3.0);
    s->arena_h = gb_cfg_num(p, "height", 2.0);
    s->radius = 0.09;
    s->wheel_base = 0.12;
    s->v_max = gb_cfg_num(p, "speed", 0.6);         /* metres per second at 100 % duty */
    s->left_sign = gb_cfg_num(p, "left_sign", -1);
    s->start_x = gb_cfg_num(p, "x", 0.4);
    s->start_y = gb_cfg_num(p, "y", 0.4);
    s->start_th = gb_cfg_num(p, "heading", 0) * PI / 180.0;
    if (gb_cfg_int(p, "boxes", 1)) {
        static const box_t layout[] = { { 1.1, 0.0, 0.25, 0.9 }, { 1.9, 1.1, 0.25, 0.9 }, { 0.5, 1.3, 0.5, 0.2 }, { 2.45, 0.45, 0.2, 0.2 } };
        s->nbox = (int)(sizeof layout / sizeof layout[0]);
        memcpy(s->box, layout, sizeof layout);
    }
    rover_reset(s);
    if (hits(s, s->x, s->y)) return -1;
    s->last_ns = gb_now(p->board);
    gb_timer_start(p, 0, TICK_NS);
    return 0;
}

static void rover_timer(gb_part_t *p, int id)
{
    (void)id;
    rover_t *s = p->state;
    uint64_t now = gb_now(p->board);
    double dt = (double)(now - s->last_ns) / 1e9;
    s->last_ns = now;
    if (dt > 0.1) dt = 0.1;                         /* the daemon was paused: do not teleport */
    gb_rover_step(p, dt);
    gb_timer_start(p, 0, TICK_NS);
}

static int rover_set(gb_part_t *p, const char *key, double v)
{
    rover_t *s = p->state;
    if (!strcmp(key, "reset")) { rover_reset(s); feed_sensors(p); return 0; }
    if (!strcmp(key, "replug")) { s->last_ns = gb_now(p->board); gb_timer_start(p, 0, TICK_NS); return 0; }
    if (!strcmp(key, "x") && !hits(s, v, s->y)) { s->x = v; return 0; }
    if (!strcmp(key, "y") && !hits(s, s->x, v)) { s->y = v; return 0; }
    if (!strcmp(key, "heading")) { s->th = v * PI / 180.0; return 0; }
    return -1;
}

static void rover_json(gb_part_t *p, gb_buf_t *o)
{
    rover_t *s = p->state;
    gb_buf_printf(o, "\"x\":%.3f,\"y\":%.3f,\"theta\":%.4f,\"range\":%.3f,\"odometer\":%.2f,\"collisions\":%d,"
                     "\"radius\":%.3f,\"arena\":[%.2f,%.2f],\"boxes\":[",
                  s->x, s->y, s->th, s->range, s->odometer, s->collisions, s->radius, s->arena_w, s->arena_h);
    for (int i = 0; i < s->nbox; i++)
        gb_buf_printf(o, "%s[%.2f,%.2f,%.2f,%.2f]", i ? "," : "", s->box[i].x, s->box[i].y, s->box[i].w, s->box[i].h);
    gb_buf_printf(o, "],\"trail\":[");
    for (int i = 0; i < s->trail_n; i++) {
        int k = (s->trail_head + TRAIL - s->trail_n + i) % TRAIL;
        gb_buf_printf(o, "%s[%.2f,%.2f]", i ? "," : "", s->trail[k][0], s->trail[k][1]);
    }
    gb_buf_printf(o, "]");
}

const gb_part_ops_t gb_part_rover = {
    .type = "rover", .summary = "Two-wheel robot in an arena, wired to motor, sonar and IMU parts",
    .init = rover_init, .timer = rover_timer, .set = rover_set, .json = rover_json,
};
