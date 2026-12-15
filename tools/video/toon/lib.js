// Drawing helpers and the cast of the GhostBoard film. Everything is SVG in a
// 1920x1080 frame, drawn as flat colour with thick navy ink.
// SPDX-FileCopyrightText: 2026 Mohit Rawat
// SPDX-License-Identifier: Apache-2.0
"use strict";
const C = {
  paper: "#f3ead7", cream: "#fbf6ea", ink: "#23284f", teal: "#2a9d8f", green: "#3c9a68", pcb: "#2f8a5f",
  orange: "#ef7b45", pink: "#e8608f", yellow: "#f3c443", red: "#d8452f", mint: "#e4f4ec", sky: "#a9d3e6",
  wood: "#e0a75e", grey: "#c9c2b2", lilac: "#b9b3e0",
};
const INK = `stroke="${C.ink}" stroke-linejoin="round" stroke-linecap="round"`;

/* ---------------------------------------------------------------- timing */
const clamp = (x, a = 0, b = 1) => Math.max(a, Math.min(b, x));
const prog = (t, a, b) => b <= a ? (t >= a ? 1 : 0) : clamp((t - a) / (b - a));
const E = {
  lin: x => x,
  out: x => 1 - Math.pow(1 - x, 3),
  in: x => x * x * x,
  io: x => x < .5 ? 4 * x * x * x : 1 - Math.pow(-2 * x + 2, 3) / 2,
  back: x => { const c = 1.9, c3 = c + 1; return 1 + c3 * Math.pow(x - 1, 3) + c * Math.pow(x - 1, 2); },
  el: x => x === 0 || x === 1 ? x : Math.pow(2, -9 * x) * Math.sin((x * 10 - .75) * (2 * Math.PI) / 3) + 1,
};
const tw = (t, a, b, e = E.out) => e(prog(t, a, b));          // 0..1 between a and b
const pop = (t, a, d = .42) => E.back(prog(t, a, a + d));     // 0..1 with an overshoot
const lerp = (a, b, k) => a + (b - a) * k;
const wob = (t, f = 1, a = 1, p = 0) => Math.sin((t * f + p) * Math.PI * 2) * a;
// A "held" value that steps 12 times a second, like hand-drawn animation on twos.
const twos = t => Math.floor(t * 12) / 12;

/* ---------------------------------------------------------------- DOM */
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];
function T(el, x = 0, y = 0, s = 1, r = 0, sy) {     // place a group: translate, rotate, scale
  if (!el) return;
  el.setAttribute("transform", `translate(${x.toFixed(2)} ${y.toFixed(2)}) rotate(${r.toFixed(2)}) scale(${s.toFixed(4)} ${(sy == null ? s : sy).toFixed(4)})`);
}
const O = (el, o) => { if (el) el.setAttribute("opacity", clamp(o).toFixed(3)); };
const show = (el, on) => { if (el) el.style.display = on ? "" : "none"; };
function blink(g, t, every = 3.1, phase = 0) {        // eyes close for 0.12 s every few seconds
  const k = ((t + phase) % every) < .12 ? .1 : 1;
  $$(".eye", g).forEach(e => e.style.transform = `scaleY(${k})`);
}
function look(g, dx, dy) { $$(".pupil", g).forEach(p => p.setAttribute("transform", `translate(${dx} ${dy})`)); }

/* ---------------------------------------------------------------- parts */
function eye(x, y, r = 22) {
  return `<g class="eye"><ellipse cx="${x}" cy="${y}" rx="${r}" ry="${r * 1.12}" fill="#fff" ${INK} stroke-width="5"/>
    <g class="pupil"><circle cx="${x}" cy="${y + r * .1}" r="${r * .52}" fill="${C.ink}"/><circle cx="${x - r * .2}" cy="${y - r * .15}" r="${r * .17}" fill="#fff"/></g></g>`;
}
const eyes = (x, y, gap = 58, r = 22) => eye(x - gap / 2, y, r) + eye(x + gap / 2, y, r);
const mouth = (x, y, w = 26, smile = 8, cls = "mouth") =>
  `<path class="${cls}" d="M${x - w / 2} ${y} Q${x} ${y + smile} ${x + w / 2} ${y}" fill="none" ${INK} stroke-width="5"/>`;
const cheeks = (x, y, gap = 110) =>
  `<ellipse cx="${x - gap / 2}" cy="${y}" rx="16" ry="9" fill="${C.pink}" opacity=".55"/><ellipse cx="${x + gap / 2}" cy="${y}" rx="16" ry="9" fill="${C.pink}" opacity=".55"/>`;

// Poster type: cream letters with a navy shadow, or any fill.
function poster(txt, x, y, size, fill = C.cream, anchor = "middle", shadow = C.ink, extra = "") {
  const d = Math.max(3, size * .055);
  return `<g ${extra}><text x="${x + d}" y="${y + d}" text-anchor="${anchor}" style="font:${size}px Anton;fill:${shadow}">${txt}</text>
    <text x="${x}" y="${y}" text-anchor="${anchor}" style="font:${size}px Anton;fill:${fill};stroke:${C.ink};stroke-width:${Math.max(2, size * .02)}px;paint-order:stroke">${txt}</text></g>`;
}
const serif = (txt, x, y, size, fill = C.ink, anchor = "middle", w = 500) =>
  `<text x="${x}" y="${y}" text-anchor="${anchor}" style="font:italic ${w} ${size}px Fraunces;fill:${fill}">${txt}</text>`;
const mono = (txt, x, y, size, fill = C.ink, anchor = "start", w = 600) =>
  `<text x="${x}" y="${y}" text-anchor="${anchor}" style="font:${w} ${size}px JBM;fill:${fill}">${txt}</text>`;
const sans = (txt, x, y, size, fill = C.ink, anchor = "start", w = 700) =>
  `<text x="${x}" y="${y}" text-anchor="${anchor}" style="font:${w} ${size}px 'DM Sans';fill:${fill}">${txt}</text>`;

// A paper card: cream, ink border, hard shadow.
const card = (x, y, w, h, fill = C.cream, r = 10, sw = 5) =>
  `<rect x="${x + 8}" y="${y + 8}" width="${w}" height="${h}" rx="${r}" fill="${C.ink}"/><rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${fill}" ${INK} stroke-width="${sw}"/>`;

// The background: paper with a halftone wall, and a desk below.
function room(deskY = 790, deskFill = C.wood) {
  return `<rect x="-40" y="-40" width="2000" height="1160" fill="${C.paper}"/><rect x="-40" y="-40" width="2000" height="${deskY + 40}" fill="url(#wall)"/>
    <rect x="-40" y="${deskY}" width="2000" height="${1120 - deskY}" fill="${deskFill}"/><rect x="-40" y="${deskY}" width="2000" height="${1120 - deskY}" fill="url(#dotsS)" opacity=".22"/>
    <path d="M-40 ${deskY} H1960" ${INK} stroke-width="7"/>
    <path d="M0 ${deskY + 52} C500 ${deskY + 46} 1300 ${deskY + 58} 1920 ${deskY + 50}" fill="none" ${INK} stroke-width="3" opacity=".45"/>
    <path d="M0 ${deskY + 140} C600 ${deskY + 150} 1200 ${deskY + 132} 1920 ${deskY + 144}" fill="none" ${INK} stroke-width="3" opacity=".35"/>`;
}
// Light rays from the centre, for poster moments.
function burst(cx, cy, n, c1, c2, r = 1600) {
  let s = `<circle cx="${cx}" cy="${cy}" r="${r}" fill="${c1}"/>`;
  for (let i = 0; i < n; i++) {
    const a0 = i / n * Math.PI * 2, a1 = (i + .5) / n * Math.PI * 2;
    s += `<path d="M${cx} ${cy}L${cx + Math.cos(a0) * r} ${cy + Math.sin(a0) * r}L${cx + Math.cos(a1) * r} ${cy + Math.sin(a1) * r}Z" fill="${c2}"/>`;
  }
  return s;
}

/* ---------------------------------------------------------------- the cast */
// GhostBoard's ghost: a sheet ghost with a GPIO header on its head.
function ghost(fill = C.mint) {
  let pins = "";
  for (let i = 0; i < 8; i++) pins += `<rect x="${-62 + i * 16}" y="-150" width="9" height="20" rx="2" fill="${C.yellow}" ${INK} stroke-width="2.5"/>`;
  return `<g class="gh-body">
    <path d="M-110 50 V-30 C-110 -100 -60 -140 0 -140 C60 -140 110 -100 110 -30 V70 q-18 34 -37 0 q-18 -30 -36 0 q-19 34 -37 0 q-18 -30 -37 0 q-18 34 -36 0 q-19 -30 -37 0 Z"
      fill="${fill}" ${INK} stroke-width="7"/>
    <path d="M40 -128 C90 -100 104 -60 104 -10 V64 q-14 22 -30 2 V-10 C74 -60 66 -100 40 -128Z" fill="url(#dots)" opacity=".28"/>
    <rect x="-72" y="-138" width="144" height="16" rx="4" fill="${C.ink}"/>${pins}
    ${eyes(0, -40, 70, 26)}${cheeks(0, 2, 128)}${mouth(0, 8, 28, 11)}
  </g>`;
}
// A program, drawn as a window with a face.
function win(title, fill = C.cream, w = 280, h = 200) {
  return `<rect x="${-w / 2 + 9}" y="${-h / 2 + 9}" width="${w}" height="${h}" rx="16" fill="${C.ink}"/>
    <rect x="${-w / 2}" y="${-h / 2}" width="${w}" height="${h}" rx="16" fill="${fill}" ${INK} stroke-width="6"/>
    <path d="M${-w / 2} ${-h / 2 + 44} H${w / 2}" ${INK} stroke-width="5"/>
    <circle cx="${-w / 2 + 24}" cy="${-h / 2 + 22}" r="7" fill="${C.red}"/><circle cx="${-w / 2 + 46}" cy="${-h / 2 + 22}" r="7" fill="${C.yellow}"/><circle cx="${-w / 2 + 68}" cy="${-h / 2 + 22}" r="7" fill="${C.green}"/>
    ${mono(title, -w / 2 + 88, -h / 2 + 30, 19)}
    ${eyes(0, 12, 66, 21)}${mouth(0, 58, 30, 9)}`;
}
// A chip with legs and a face.
function chip(label, fill = C.orange, w = 170, h = 150, face = true) {
  let legs = "";
  for (let i = 0; i < 4; i++) {
    const y = -h / 2 + 26 + i * (h - 52) / 3;
    legs += `<path d="M${-w / 2} ${y}h-22M${w / 2} ${y}h22" ${INK} stroke-width="8"/>`;
  }
  return `${legs}<rect x="${-w / 2 + 8}" y="${-h / 2 + 8}" width="${w}" height="${h}" rx="18" fill="${C.ink}"/>
    <rect x="${-w / 2}" y="${-h / 2}" width="${w}" height="${h}" rx="18" fill="${fill}" ${INK} stroke-width="6"/>
    <rect x="${-w / 2}" y="${h / 2 - 50}" width="${w}" height="50" rx="0" fill="url(#dots)" opacity=".22"/>
    ${face ? eyes(0, -14, 56, 19) + mouth(0, 26, 24, 7) : ""}
    ${label ? mono(label, 0, h / 2 + 46, 24, C.ink, "middle", 700) : ""}`;
}
// A Raspberry-Pi-sized board (no logo): green PCB, header, SoC, ports.
function board(w = 560, h = 370, ghosted = false) {
  const st = ghosted ? `stroke-dasharray="16 12"` : "";
  let pins = "";
  for (let i = 0; i < 20; i++) pins += `<circle cx="${-w / 2 + 60 + i * 19}" cy="${-h / 2 + 22}" r="5" fill="${C.yellow}"/><circle cx="${-w / 2 + 60 + i * 19}" cy="${-h / 2 + 40}" r="5" fill="${C.yellow}"/>`;
  return `<g class="bd-shadow"><rect x="${-w / 2 + 12}" y="${-h / 2 + 12}" width="${w}" height="${h}" rx="22" fill="${C.ink}" opacity="${ghosted ? .15 : 1}"/></g>
    <rect class="bd-pcb" x="${-w / 2}" y="${-h / 2}" width="${w}" height="${h}" rx="22" fill="${ghosted ? C.mint : C.pcb}" ${INK} stroke-width="7" ${st}/>
    <g class="bd-parts" opacity="${ghosted ? .55 : 1}">
    <rect x="${-w / 2 + 46}" y="${-h / 2 + 10}" width="${20 * 19 + 10}" height="42" rx="5" fill="${C.ink}"/>${pins}
    ${[[-w / 2 + 26, -h / 2 + 26], [w / 2 - 26, -h / 2 + 26], [-w / 2 + 26, h / 2 - 26], [w / 2 - 26, h / 2 - 26]].map(([x, y]) => `<circle cx="${x}" cy="${y}" r="11" fill="${C.paper}" ${INK} stroke-width="4"/>`).join("")}
    <rect x="-90" y="-30" width="130" height="130" rx="10" fill="#2b2f45" ${INK} stroke-width="5"/>${mono("SoC", -25, 44, 26, C.cream, "middle", 700)}
    <rect x="${w / 2 - 70}" y="-70" width="92" height="66" rx="6" fill="${C.grey}" ${INK} stroke-width="5"/><rect x="${w / 2 - 70}" y="20" width="92" height="66" rx="6" fill="${C.grey}" ${INK} stroke-width="5"/>
    <rect x="${w / 2 - 64}" y="110" width="80" height="52" rx="6" fill="${C.grey}" ${INK} stroke-width="5"/>
    <path d="M${-w / 2 + 70} ${h / 2 - 40} h120 M${-w / 2 + 70} ${h / 2 - 60} h90 M${-w / 2 + 70} ${h / 2 - 80} h140" stroke="${C.yellow}" stroke-width="5" stroke-linecap="round" opacity=".7"/>
    </g>`;
}
// A DC motor with a face and a three-blade fan on its shaft.
function motor() {
  let blades = "";
  for (let i = 0; i < 3; i++) blades += `<path d="M0 0 C 26 -18 70 -22 96 -6 C 74 10 30 14 0 0Z" fill="${C.orange}" ${INK} stroke-width="5" transform="rotate(${i * 120})"/>`;
  return `<g class="mo-shadow"><ellipse cx="0" cy="150" rx="210" ry="26" fill="${C.ink}" opacity=".22"/></g>
    <g class="mo-feet"><path d="M-120 112 l-22 40 h70 l-10 -40Z M90 112 l-10 40 h70 l-22 -40Z" fill="${C.ink}"/></g>
    <g class="mo-body"><rect x="-170" y="-115" width="300" height="235" rx="34" fill="${C.teal}" ${INK} stroke-width="7"/>
    <rect x="-170" y="40" width="300" height="80" fill="url(#dots)" opacity=".25"/>
    <path d="M-120 -115 v235 M80 -115 v235" ${INK} stroke-width="5" opacity=".6"/>
    <rect x="130" y="-50" width="56" height="70" rx="10" fill="${C.grey}" ${INK} stroke-width="6"/>
    <path d="M186 -15 h60" ${INK} stroke-width="14"/></g>
    <g class="mo-face">${eyes(-20, -28, 74, 25)}${mouth(-20, 34, 34, 10)}</g>
    <g class="mo-fan" transform="translate(262 -15)"><g class="mo-blur" opacity="0"><circle r="100" fill="${C.orange}" opacity=".35"/><circle r="100" fill="url(#dotsS)" opacity=".25"/></g><g class="mo-blades">${blades}<circle r="17" fill="${C.cream}" ${INK} stroke-width="6"/></g></g>`;
}
// A thermometer with a face.
function thermo(fill = C.red) {
  return `<rect x="-34" y="-190" width="68" height="300" rx="34" fill="${C.cream}" ${INK} stroke-width="6"/>
    <rect class="th-level" x="-16" y="-20" width="32" height="150" rx="16" fill="${fill}"/>
    <circle cx="0" cy="140" r="58" fill="${fill}" ${INK} stroke-width="6"/>
    ${[0, 1, 2, 3, 4, 5].map(i => `<path d="M34 ${-150 + i * 42} h-16" ${INK} stroke-width="4"/>`).join("")}
    <g transform="translate(0 132)">${eyes(0, 0, 40, 13)}${mouth(0, 26, 18, 5)}</g>`;
}
function envelope(fill = C.cream) {
  return `<rect x="-46" y="-30" width="92" height="60" rx="6" fill="${fill}" ${INK} stroke-width="5"/><path d="M-44 -27 L0 6 L44 -27" fill="none" ${INK} stroke-width="5"/>`;
}
// A rubber stamp: a bordered word in red ink, scaled in by stamp().
function stampArt(lines, color = C.red, w = 420, size = 76) {
  const h = 40 + lines.length * size * 1.02;
  return `<g filter="url(#stampink)"><rect x="${-w / 2}" y="${-h / 2}" width="${w}" height="${h}" rx="14" fill="none" stroke="${color}" stroke-width="11"/>
    ${lines.map((l, i) => `<text x="0" y="${-h / 2 + 20 + size * .86 + i * size * 1.02}" text-anchor="middle" style="font:${size}px Anton;fill:${color};letter-spacing:2px">${l}</text>`).join("")}</g>`;
}
// Stamp in: big and transparent, then down with a little bounce.
function stamp(el, t, at, x, y, r = -10) {
  const k = prog(t, at, at + .16);
  const s = t < at ? 2.4 : k < 1 ? lerp(2.4, .94, E.in(k)) : 1 - .06 * Math.exp(-(t - at - .16) * 14) * Math.cos((t - at - .16) * 30);
  O(el, t < at ? 0 : Math.min(1, k * 1.6));
  T(el, x, y, s, r);
}
function cloud(fill = C.grey) {
  return `<path d="M-150 40 C-190 40 -200 -20 -150 -30 C-150 -90 -70 -100 -50 -60 C-30 -120 70 -120 80 -50 C130 -70 180 -20 150 30 C170 60 140 80 110 70 H-130 C-170 70 -175 45 -150 40Z" fill="${fill}" ${INK} stroke-width="7"/>
    <path d="M-150 40 H140" fill="none" stroke="url(#dots)" stroke-width="30" opacity=".3"/>`;
}
const bolt = (fill = C.yellow) => `<path d="M10 -120 L-46 10 H0 L-22 120 L60 -20 H14 L42 -120Z" fill="${fill}" ${INK} stroke-width="7"/>`;
// A drawn arrow from (x1,y1) to (x2,y2) that bends by "bend", drawn in up to k (0..1).
function arrowPath(x1, y1, x2, y2, bend = 60) {
  const mx = (x1 + x2) / 2, my = (y1 + y2) / 2, dx = x2 - x1, dy = y2 - y1, L = Math.hypot(dx, dy) || 1;
  const cx = mx - dy / L * bend, cy = my + dx / L * bend;
  return { d: `M${x1} ${y1} Q${cx} ${cy} ${x2} ${y2}`, head: Math.atan2(y2 - cy, x2 - cx) * 180 / Math.PI };
}
function arrow(x1, y1, x2, y2, bend = 60, color = C.ink, w = 7) {
  const a = arrowPath(x1, y1, x2, y2, bend);
  return `<g class="arrow"><path class="ar-line" d="${a.d}" fill="none" stroke="${color}" stroke-width="${w}" stroke-linecap="round" pathLength="1" stroke-dasharray="1 1" stroke-dashoffset="1"/>
    <path class="ar-head" d="M-26 -16 L0 0 L-26 16" fill="none" stroke="${color}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round" transform="translate(${x2} ${y2}) rotate(${a.head})" opacity="0"/></g>`;
}
function drawArrow(g, k) {      // draw an arrow() in: 0 nothing, 1 all of it
  if (!g) return;
  $(".ar-line", g).setAttribute("stroke-dashoffset", (1 - k).toFixed(3));
  O($(".ar-head", g), k > .92 ? 1 : 0);
}
// A tick mark that draws itself.
const tick = (x, y, s = 1, color = C.green) =>
  `<path class="tk" d="M${x - 22 * s} ${y} l${16 * s} ${18 * s} l${32 * s} ${-36 * s}" fill="none" stroke="${color}" stroke-width="${10 * s}" stroke-linecap="round" stroke-linejoin="round" pathLength="1" stroke-dasharray="1 1" stroke-dashoffset="1"/>`;
const drawTick = (el, k) => el && el.setAttribute("stroke-dashoffset", (1 - clamp(k)).toFixed(3));
// Speed lines.
const zips = (n, x, y, w, h) => [...Array(n)].map((_, i) => `<path d="M${x} ${y + i * h / Math.max(1, n - 1)} h${w * (0.5 + 0.5 * ((i * 37) % 10) / 10)}" ${INK} stroke-width="6" />`).join("");
// Sweat drop.
const drop = (x, y, s = 1) => `<path d="M${x} ${y - 22 * s} C${x + 14 * s} ${y - 2 * s} ${x + 14 * s} ${y + 14 * s} ${x} ${y + 14 * s} C${x - 14 * s} ${y + 14 * s} ${x - 14 * s} ${y - 2 * s} ${x} ${y - 22 * s}Z" fill="${C.sky}" ${INK} stroke-width="4"/>`;
// A bug: the kind that lives in code.
function bug(fill = C.red) {
  return `${[-1, 1].map(s => [-18, 0, 18].map(y => `<path d="M${s * 20} ${y} q${s * 22} -6 ${s * 34} ${8 + y * .4}" fill="none" ${INK} stroke-width="5"/>`).join("")).join("")}
    <path d="M-10 -40 q-6 -18 -20 -22 M10 -40 q6 -18 20 -22" fill="none" ${INK} stroke-width="5"/>
    <ellipse cx="0" cy="6" rx="30" ry="38" fill="${fill}" ${INK} stroke-width="6"/><path d="M0 -20 V42" ${INK} stroke-width="4"/>
    <circle cx="0" cy="-32" r="20" fill="${C.ink}"/><circle cx="-7" cy="-34" r="6" fill="#fff"/><circle cx="7" cy="-34" r="6" fill="#fff"/>
    <circle cx="-7" cy="-33" r="2.6" fill="${C.ink}"/><circle cx="7" cy="-33" r="2.6" fill="${C.ink}"/>`;
}
// A car with a face in its windscreen.
function car() {
  return `<path d="M-200 40 V0 q0 -20 20 -24 l60 -10 l50 -60 h150 l60 60 l60 10 q20 4 20 24 v40Z" fill="${C.red}" ${INK} stroke-width="7"/>
    <path d="M-100 -36 l40 -48 h60 v48Z M20 -36 v-48 h50 l46 48Z" fill="${C.sky}" ${INK} stroke-width="5"/>
    ${eyes(-48, -56, 34, 11)}
    <circle cx="-120" cy="44" r="40" fill="${C.ink}"/><circle cx="-120" cy="44" r="16" fill="${C.grey}"/><circle cx="130" cy="44" r="40" fill="${C.ink}"/><circle cx="130" cy="44" r="16" fill="${C.grey}"/>`;
}
// A robot arm.
function arm() {
  return `<rect x="-70" y="120" width="140" height="40" rx="10" fill="${C.ink}"/><circle cx="0" cy="110" r="34" fill="${C.orange}" ${INK} stroke-width="6"/>
    <path d="M0 110 L40 -20" stroke="${C.ink}" stroke-width="46" stroke-linecap="round"/><path d="M0 110 L40 -20" stroke="${C.orange}" stroke-width="32" stroke-linecap="round"/>
    <circle cx="40" cy="-20" r="26" fill="${C.yellow}" ${INK} stroke-width="6"/>
    <path d="M40 -20 L150 -60" stroke="${C.ink}" stroke-width="40" stroke-linecap="round"/><path d="M40 -20 L150 -60" stroke="${C.orange}" stroke-width="26" stroke-linecap="round"/>
    <path d="M150 -60 l40 -30 M150 -60 l46 6" stroke="${C.ink}" stroke-width="12" stroke-linecap="round"/>
    ${eyes(-2, 106, 30, 9)}`;
}
