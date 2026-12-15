/*
 * The bench: a small HTTP server that serves the web page and a JSON API.
 *
 *   GET /                         the bench page
 *   GET /api/state                board state as JSON
 *   GET /api/events               the same, pushed as server-sent events
 *   GET /api/log?after=N          bus transaction log entries after sequence N
 *   GET /api/parts                catalogue of part types
 *   GET|POST /api/set?part=&key=&value=   change an input (button, slider, fault)
 *   GET|POST /api/setmany?part=&k1=v1&k2=v2   change several inputs at once (the phone)
 *
 * It listens inside the QNX target. The host only reaches it through a
 * loopback port forward unless the user chooses otherwise.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ghostd.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

extern const unsigned char gb_web_index[];
extern const unsigned int gb_web_index_len;

static int g_listen_fd = -1;

static int send_all(int fd, const char *d, size_t n)
{
    while (n) {
        ssize_t w = send(fd, d, n, 0);
        if (w <= 0) { if (w < 0 && errno == EINTR) continue; return -1; }
        d += w;
        n -= (size_t)w;
    }
    return 0;
}

static int respond(int fd, int code, const char *type, const char *body, size_t len)
{
    char head[256];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                     code, code == 200 ? "OK" : code == 404 ? "Not Found" : "Bad Request", type, len);
    if (send_all(fd, head, (size_t)n)) return -1;
    return send_all(fd, body, len);
}

static int respond_text(int fd, int code, const char *text)
{
    return respond(fd, code, "text/plain; charset=utf-8", text, strlen(text));
}

/* Copy one query parameter into out, decoding %XX and '+'. Returns 0 if found. */
static int query_get(const char *query, const char *key, char *out, size_t outlen)
{
    size_t klen = strlen(key);
    for (const char *p = query; p && *p;) {
        const char *amp = strchr(p, '&');
        size_t seg = amp ? (size_t)(amp - p) : strlen(p);
        if (seg > klen && !strncmp(p, key, klen) && p[klen] == '=') {
            size_t o = 0;
            for (size_t i = klen + 1; i < seg && o + 1 < outlen; i++) {
                if (p[i] == '%' && i + 2 < seg) {
                    char hex[3] = { p[i + 1], p[i + 2], 0 };
                    out[o++] = (char)strtol(hex, NULL, 16);
                    i += 2;
                } else {
                    out[o++] = p[i] == '+' ? ' ' : p[i];
                }
            }
            out[o] = 0;
            return 0;
        }
        p = amp ? amp + 1 : NULL;
    }
    return -1;
}

static void handle_events(int fd)
{
    static const char head[] =
        "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
        "Connection: keep-alive\r\nX-Accel-Buffering: no\r\n\r\n";
    if (send_all(fd, head, sizeof head - 1)) return;
    gb_buf_t buf;
    gb_buf_init(&buf);
    uint64_t seen = (uint64_t)-1;
    for (;;) {
        gbd_lock();
        /* Wake on change, and at least twice a second so time-based displays decay. */
        gbd_wait_change(seen, 500);
        seen = gb_version(g_board);
        gb_buf_reset(&buf);
        gb_buf_printf(&buf, "data: ");
        gb_board_json(g_board, &buf);
        gb_buf_printf(&buf, "\n\n");
        gbd_unlock();
        if (!buf.data || send_all(fd, buf.data, buf.len)) break;
        usleep(30000);      /* at most about 30 frames per second */
    }
    gb_buf_free(&buf);
}

static void handle(int fd)
{
    char req[2048];
    size_t have = 0;
    while (have + 1 < sizeof req) {
        ssize_t r = recv(fd, req + have, sizeof req - 1 - have, 0);
        if (r <= 0) return;
        have += (size_t)r;
        req[have] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    char method[8], target[1024];
    if (sscanf(req, "%7s %1023s", method, target) != 2) { respond_text(fd, 400, "bad request\n"); return; }
    char *query = strchr(target, '?');
    if (query) *query++ = 0;
    else query = "";

    gb_buf_t buf;
    gb_buf_init(&buf);
    if (!strcmp(target, "/") || !strcmp(target, "/index.html")) {
        respond(fd, 200, "text/html; charset=utf-8", (const char *)gb_web_index, gb_web_index_len);
    } else if (!strcmp(target, "/api/state")) {
        gbd_lock();
        gb_board_json(g_board, &buf);
        gbd_unlock();
        respond(fd, 200, "application/json", buf.data ? buf.data : "{}", buf.len);
    } else if (!strcmp(target, "/api/events")) {
        handle_events(fd);
    } else if (!strcmp(target, "/api/log")) {
        char v[32];
        uint64_t after = query_get(query, "after", v, sizeof v) ? 0 : strtoull(v, NULL, 10);
        gbd_lock();
        gb_log_json(g_board, after, &buf);
        gbd_unlock();
        respond(fd, 200, "application/json", buf.data ? buf.data : "[]", buf.len);
    } else if (!strcmp(target, "/api/parts")) {
        gb_buf_printf(&buf, "[");
        for (int i = 0; i < gb_num_ops(); i++) {
            const gb_part_ops_t *o = gb_ops_at(i);
            gb_buf_printf(&buf, "%s{\"type\":", i ? "," : "");
            gb_buf_json_str(&buf, o->type);
            gb_buf_printf(&buf, ",\"summary\":");
            gb_buf_json_str(&buf, o->summary);
            gb_buf_printf(&buf, "}");
        }
        gb_buf_printf(&buf, "]");
        respond(fd, 200, "application/json", buf.data, buf.len);
    } else if (!strcmp(target, "/api/set")) {
        char part[40], key[24], value[32];
        if (query_get(query, "part", part, sizeof part) || query_get(query, "key", key, sizeof key) ||
            query_get(query, "value", value, sizeof value)) {
            respond_text(fd, 400, "need part, key and value\n");
        } else {
            /* Faults may be given by name: value=bitflip */
            double v = strtod(value, NULL);
            if (!strcmp(key, "fault")) {
                int f = gb_fault_parse(value);
                v = f < 0 ? -1 : f;
            }
            gbd_lock();
            int rc = gb_part_set(g_board, part, key, v);
            gbd_unlock();
            if (rc) respond_text(fd, 400, "unknown part or key, or the part is unplugged\n");
            else respond_text(fd, 200, "ok\n");
        }
    } else if (!strcmp(target, "/api/setmany")) {
        /* Several numeric inputs of one part in one request, applied under
         * one lock: the phone page sends its whole pose ten times a second. */
        char part[40];
        if (query_get(query, "part", part, sizeof part)) {
            respond_text(fd, 400, "need part\n");
        } else {
            int bad = 0, n = 0;
            gbd_lock();
            for (char *save = NULL, *kv = strtok_r(query, "&", &save); kv; kv = strtok_r(NULL, "&", &save)) {
                char *eq = strchr(kv, '=');
                if (!eq || !strncmp(kv, "part=", 5)) continue;
                *eq = 0;
                if (!strcmp(kv, "fault")) { bad++; continue; }     /* faults go through /api/set */
                if (gb_part_set(g_board, part, kv, strtod(eq + 1, NULL))) bad++;
                else n++;
            }
            gbd_unlock();
            if (bad || !n) respond_text(fd, 400, "unknown part or key, or the part is unplugged\n");
            else respond_text(fd, 200, "ok\n");
        }
    } else {
        respond_text(fd, 404, "not found\n");
    }
    gb_buf_free(&buf);
}

static void *client_thread(void *arg)
{
    int fd = (int)(intptr_t)arg;
    handle(fd);
    close(fd);
    return NULL;
}

static void *accept_thread(void *arg)
{
    (void)arg;
    for (;;) {
        int fd = accept(g_listen_fd, NULL, NULL);
        if (fd < 0) { if (errno == EINTR) continue; gbd_logf("accept: %s", strerror(errno)); sleep(1); continue; }
        pthread_t tid;
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&tid, &at, client_thread, (void *)(intptr_t)fd)) close(fd);
        pthread_attr_destroy(&at);
    }
    return NULL;
}

int gbd_http_start(int port)
{
    signal(SIGPIPE, SIG_IGN);       /* a closed browser tab must not kill the daemon */
    g_listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_listen_fd < 0) { gbd_logf("socket: %s", strerror(errno)); return -1; }
    int one = 1;
    setsockopt(g_listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons((uint16_t)port);
    if (bind(g_listen_fd, (struct sockaddr *)&sa, sizeof sa) || listen(g_listen_fd, 16)) {
        gbd_logf("cannot listen on port %d: %s", port, strerror(errno));
        return -1;
    }
    pthread_t tid;
    if (pthread_create(&tid, NULL, accept_thread, NULL)) return -1;
    gbd_logf("bench at http://<target>:%d/", port);
    return 0;
}
