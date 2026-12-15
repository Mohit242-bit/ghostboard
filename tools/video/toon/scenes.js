// The scenes of the GhostBoard film, in order. Each one has:
//   name     its narration block in script.txt (and its voice line)
//   svg(w)   its drawing; w("word") is when that word is said, in scene time
//   draw(t, g, w)  moves things for scene time t
//   screen   a real session on a monitor: src (a ?replay=...&render page), from, speed
//   tag      the corner label; {text} for a real QNX session
//   sfx(w)   sounds: [[time, name, gain], ...]
// SPDX-FileCopyrightText: 2026 Mohit Rawat
// SPDX-License-Identifier: Apache-2.0
"use strict";

// The monitor that real sessions play on: glass at (x, y, w, h).
const MON = { x: 205, y: 62, w: 1510, h: 849 };
function monitorUnder(m = MON) {
  const b = 30, x0 = m.x - b, y0 = m.y - b, w = m.w + 2 * b, h = m.h + 2 * b;
  return `<rect x="${x0 + 14}" y="${y0 + 14}" width="${w}" height="${h}" rx="30" fill="${C.ink}"/>
    <path d="M${960 - 90} ${y0 + h} l-30 70 h240 l-30 -70Z" fill="#3a3f63" ${INK} stroke-width="7"/>`;
}
function monitor(m = MON, label = "") {
  const b = 30, x0 = m.x - b, y0 = m.y - b, w = m.w + 2 * b, h = m.h + 2 * b;
  return `<path fill-rule="evenodd" d="M${x0 + 30} ${y0} h${w - 60} a30 30 0 0 1 30 30 v${h - 60} a30 30 0 0 1 -30 30 h${-(w - 60)} a30 30 0 0 1 -30 -30 v${-(h - 60)} a30 30 0 0 1 30 -30Z
      M${m.x} ${m.y} v${m.h} h${m.w} v${-m.h}Z" fill="#3a3f63" ${INK} stroke-width="7"/>
    <rect x="${m.x}" y="${m.y}" width="${m.w}" height="${m.h}" fill="none" ${INK} stroke-width="6"/>
    <circle cx="${x0 + w - 60}" cy="${y0 + h - 15}" r="6" fill="${C.green}"/>
    ${label ? mono(label, x0 + 40, y0 + h - 8, 17, "#c8c6e0") : ""}`;
}
function screenScene(name, src, opts) {
  return Object.assign({
    name, screen: { src, x: MON.x, y: MON.y, w: MON.w, h: MON.h, vw: 1440, vh: 810, from: 0, speed: 1 },
    under: () => room(1000, C.wood) + monitorUnder(),
    svg: () => monitor(),
    tag: { text: "Real QNX 8.0 session · recorded on QEMU" },
  }, opts, { screen: Object.assign({ src, x: MON.x, y: MON.y, w: MON.w, h: MON.h, vw: 1440, vh: 810, from: 0, speed: 1 }, opts.screen || {}) });
}

const SCENES = [

/* ------------------------------------------------------------ 1. cold open */
{
  name: "cold", lead: .45, tail: .6,
  tag: "Fig. 1 · A motor asked to reverse gently",
  svg: w => `${room(800)}
    <g class="note" transform="translate(360 250)">${card(-170, -110, 340, 220, C.yellow, 6)}
      ${mono("throttle(", -130, -38, 36)}${mono("-10", -130, 22, 64, C.red, "start", 800)}${mono(")", 0, 22, 64)}
      ${serif("gently backwards, please", 0, 84, 26, C.ink, "middle")}</g>
    <g class="gauge" transform="translate(560 560) scale(1.18)">
      <circle r="190" fill="${C.ink}" transform="translate(10 10)"/><circle r="190" fill="${C.cream}" ${INK} stroke-width="8"/>
      <path d="M-150 0 A150 150 0 0 1 150 0" fill="none" stroke="${C.ink}" stroke-width="3" opacity=".3" transform="rotate(-45)"/>
      ${[...Array(21)].map((_, i) => { const a = (-135 + i * 13.5) * Math.PI / 180, r1 = i % 5 ? 150 : 135;
        return `<path d="M${Math.sin(a) * r1} ${-Math.cos(a) * r1} L${Math.sin(a) * 168} ${-Math.cos(a) * 168}" ${INK} stroke-width="${i % 5 ? 4 : 7}"/>`; }).join("")}
      <path d="M${Math.sin(-135 * Math.PI / 180) * 168} ${-Math.cos(-135 * Math.PI / 180) * 168} A168 168 0 0 1 ${Math.sin(-108 * Math.PI / 180) * 168} ${-Math.cos(-108 * Math.PI / 180) * 168}" fill="none" stroke="${C.red}" stroke-width="16" opacity=".85"/>
      ${mono("-100", -92, 70, 24, C.ink, "middle", 700)}${mono("0", 0, -100, 26, C.ink, "middle", 700)}${mono("+100", 92, 70, 24, C.ink, "middle", 700)}
      <g class="nd"><path d="M-9 20 L0 -150 L9 20Z" fill="${C.red}" ${INK} stroke-width="5"/></g><circle r="20" fill="${C.ink}"/>
      ${sans("SPEED %", 0, 128, 28, C.ink, "middle", 800)}</g>
    <g class="readout" transform="translate(560 860)">${card(-120, -44, 240, 88, C.ink, 10, 5)}<text class="rd" x="0" y="20" text-anchor="middle" style="font:800 54px JBM;fill:${C.yellow}">0 %</text></g>
    <g class="zips" opacity="0" transform="translate(1690 420)">${zips(5, 0, 0, 170, 280)}</g>
    <g class="mot" transform="translate(1260 610)">
      <g class="solid">${motor()}</g>
      <g class="ghosty" opacity="0">${motor().replace(/<g class="mo-feet">.*?<\/g>/s, "").replace(new RegExp(C.teal, "g"), C.mint).replace(new RegExp(C.orange, "g"), "#f6e3d3").replace(/stroke-width="7"/g, `stroke-width="7" stroke-dasharray="20 13"`)}
        <path d="M-170 118 q22 46 44 0 q22 -40 44 0 q22 46 44 0 q22 -40 44 0 q22 46 44 0 q22 -40 44 0 q22 46 44 0 V60 H-170Z" fill="${C.mint}" ${INK} stroke-width="7" stroke-dasharray="20 13"/></g>
      <ellipse class="mo-o" cx="-20" cy="40" rx="15" ry="19" fill="${C.ink}" opacity="0"/>
      <g class="sweat" opacity="0">${drop(-160, -120, 1.2)}${drop(110, -140, 1)}</g></g>
    <g class="st"><g>${stampArt(["BUG"], C.red, 330, 150)}</g></g>
    <g class="small" opacity="0">${serif("in QNX's own sample code", 1000, 330, 44, C.red, "middle", 600)}</g>
    <g class="ninety" opacity="0" transform="translate(800 420)">${poster("-90!", 0, 0, 96, C.red)}</g>`,
  draw(t, g, w) {
    const tRev = w("reverse"), tRan = w("ran"), tBug = w("bug"), tNo = w("no");
    T($(".note", g), 330, 205 + (1 - pop(t, tRev - .5)) * -500, 1.08, -5 + wob(t, .3, 1.5));
    // The needle: at rest, then slammed to -90 with a wobble.
    const k = prog(t, tRan, tRan + .7), v = t < tRan ? 0 : -90 * E.el(k) + wob(twos(t), 2.3, 2) * (t > tRan + .7 ? Math.max(0, 1 - (t - tRan - .7) / 1.2) : 0);
    T($(".nd", g), 0, 0, 1, v * 1.35);
    $(".rd", g).textContent = `${Math.round(v) === 0 ? 0 : Math.round(v)} %`;
    $(".rd", g).style.fill = v < -50 ? C.red : C.yellow;
    // The fan: still, then spinning backwards hard.
    const spin = t < tRan ? 0 : -(Math.pow(Math.min(t - tRan, .6), 2) * 2000 + Math.max(0, t - tRan - .6) * 2400);
    $$(".mo-blades", g).forEach(b => b.setAttribute("transform", `rotate(${spin})`));
    $$(".mo-blur", g).forEach(b => O(b, prog(t, tRan + .2, tRan + .7) * .9));
    const shake = t > tRan + .2 ? 4 : 0, jx = wob(twos(t), 5.1, shake), jy = wob(twos(t), 3.7, shake, .3);
    T($(".mot", g), 1240 + jx, 600 + jy, 1.32);
    O($(".zips", g), prog(t, tRan + .3, tRan + .5) * (1 - prog(t, tNo, tNo + .4)));
    T($(".zips", g), 1730 + wob(twos(t), 3, 10), 420);
    O($(".sweat", g), prog(t, tRan + .5, tRan + .7));
    T($(".sweat", g), 0, wob(twos(t), 1.5, 8));
    const panic = t > tRan + .1;
    $$(".mo-face .mouth", g).forEach(m => O(m, panic ? 0 : 1));
    O($(".mo-o", g), panic ? 1 : 0);
    $$(".mo-face", g).forEach(f => look(f, panic ? 7 : -6, panic ? -4 : 2));
    blink($(".mot", g), t, 2.6);
    O($(".ninety", g), pop(t, w("ninety") - .1) * (1 - prog(t, tBug - .1, tBug + .1)));
    T($(".ninety", g), 800, 430, .4 + .6 * pop(t, w("ninety") - .1), -8);
    stamp($(".st", g), t, tBug, 1000, 175, -8);
    O($(".small", g), prog(t, w("QNX's"), w("QNX's") + .3));
    // The twist: there is no motor. It turns into a ghost of itself.
    const gk = tw(t, tNo - .1, tNo + .5);
    O($(".solid", g), 1 - gk); O($(".ghosty", g), gk);
  },
  sfx: w => [[w("reverse") - .45, "pop"], [w("ran"), "whir", .9], [w("ninety") - .1, "boing", .7], [w("bug"), "stamp"], [w("no") - .1, "shimmer", .8]],
},

/* ------------------------------------------------------------ 2. the problem: waiting */
{
  name: "problem", lead: .45, tail: .8,
  tag: "Fig. 2 · Waiting for hardware",
  svg: w => `${room(820)}
    <g class="cal" transform="translate(520 430)">${card(-210, -250, 420, 440, C.cream, 12, 6)}
      <rect x="-210" y="-250" width="420" height="92" rx="12" fill="${C.red}" ${INK} stroke-width="6"/>
      ${sans("DAYS WAITING", 0, -190, 40, C.cream, "middle", 800)}
      <text class="day" x="0" y="80" text-anchor="middle" style="font:220px Anton;fill:${C.ink}">1</text>
      ${[...Array(6)].map((_, i) => `<path d="M${-170 + i * 66} 140 l40 30 m0 -30 l-40 30" class="x" stroke="${C.red}" stroke-width="8" stroke-linecap="round" opacity="0"/>`).join("")}</g>
    <g class="snail" transform="translate(1000 720)">
      <g class="parcel" transform="translate(30 -150)">${card(-110, -95, 220, 170, C.wood, 6, 6)}<path d="M-110 -40 H110 M0 -95 V75" ${INK} stroke-width="5"/>
        ${sans("Pi BOARD", 0, 30, 26, C.ink, "middle", 800)}${sans("in transit", 0, 58, 20, C.ink, "middle", 500)}</g>
      <path d="M-150 40 C-150 -10 -120 -20 -80 -10 H120 C150 -10 170 10 170 40Z" fill="${C.yellow}" ${INK} stroke-width="6"/>
      <path d="M150 -10 l20 -70 M130 -10 l-4 -66" ${INK} stroke-width="6"/><circle cx="170" cy="-84" r="10" fill="${C.ink}"/><circle cx="126" cy="-80" r="10" fill="${C.ink}"/>
      ${mouth(150, 14, 20, 6)}</g>
    <g class="q" opacity="0">
      <g transform="translate(1580 290)">${card(-240, -165, 480, 290, C.ink, 16, 6)}
        ${sans("SHARED TEST BOARD", 0, -108, 32, C.cream, "middle", 800)}${sans("now serving", 0, -66, 26, C.grey, "middle", 600)}
        <text x="0" y="82" text-anchor="middle" style="font:150px Anton;fill:${C.red}">03</text></g>
      <g class="tk2">${card(-150, -85, 300, 175, C.cream, 8, 5)}
        ${sans("your token", 0, -34, 30, C.ink, "middle", 800)}${poster("47", 0, 66, 100, C.yellow)}</g>
    </g>`,
  draw(t, g, w) {
    const days = Math.max(1, Math.min(42, Math.floor(1 + Math.pow(prog(t, .3, w("never")), 1.3) * 41)));
    $(".day", g).textContent = days;
    $$(".x", g).forEach((x, i) => O(x, days >= (i + 1) * 7 ? 1 : 0));
    T($(".cal", g), 500, 430, 1.25 + (days % 7 === 0 ? .04 : 0), -2);
    const ks = tw(t, w("late") - .6, w("late") + .2);
    T($(".snail", g), 1000 + t * 22 - (1 - ks) * 1300, 720 + wob(twos(t), 1, 3), 1.45);
    const kq = pop(t, w("never") - .25, .5);
    T($(".q", g), (1 - kq) * 800, 0); O($(".q", g), kq > 0 ? 1 : 0);
    T($(".tk2", g), 1600, 650 + wob(twos(t), .8, 3), 1, -6 + wob(t, .5, 2));
  },
  sfx: w => [[.4, "flip", .5], [w("late") - .6, "whoosh", .5], [w("never") - .25, "pop", .8], [w("never") + .35, "ding", .3]],
},

/* ------------------------------------------------------------ 3. a bad day on the highway */
{
  name: "field", lead: .4, tail: 1.0,
  tag: "Fig. 3 · A bad day on the highway",
  svg: w => `<g class="cam">
    <rect x="-40" y="-40" width="2000" height="760" fill="${C.sky}"/><rect x="-40" y="-40" width="2000" height="760" fill="url(#wall)" opacity=".3"/>
    <g class="hills">${[0, 1].map(k => `<path d="M${-40 + k * 2000} 640 C${200 + k * 2000} 520 ${420 + k * 2000} 560 ${640 + k * 2000} 600 S${1100 + k * 2000} 500 ${1400 + k * 2000} 590 S${1800 + k * 2000} 560 ${1960 + k * 2000} 640 V720 H${-40 + k * 2000}Z" fill="${C.mint}" ${INK} stroke-width="6"/>`).join("")}</g>
    <g class="trees">${[...Array(6)].map((_, i) => `<g class="tr"><path d="M0 0 V-80" ${INK} stroke-width="12"/><circle cx="0" cy="-118" r="58" fill="${C.green}" ${INK} stroke-width="6"/><circle cx="0" cy="-118" r="58" fill="url(#dotsS)" opacity=".2"/></g>`).join("")}</g>
    <g class="sign"><path d="M0 0 V-260" ${INK} stroke-width="12"/><g transform="translate(0 -330)">${card(-170, -80, 340, 150, C.green, 10, 6)}${sans("HIGHWAY", 0, -14, 44, C.cream, "middle", 800)}${sans("next exit 12 km", 0, 34, 26, C.cream, "middle", 600)}</g></g>
    <rect x="-40" y="700" width="2000" height="420" fill="#8f8b80"/><rect x="-40" y="700" width="2000" height="420" fill="url(#dotsS)" opacity=".18"/>
    <path d="M-40 700 H1960" ${INK} stroke-width="7"/>
    <g class="dash">${[...Array(13)].map((_, i) => `<rect x="${i * 200}" y="985" width="110" height="18" rx="6" fill="${C.cream}" ${INK} stroke-width="3"/>`).join("")}</g>
    <g class="car"><ellipse cx="20" cy="92" rx="250" ry="16" fill="${C.ink}" opacity=".25"/>${car()}
      <g transform="translate(200 18)"><rect x="-17" y="-15" width="34" height="30" rx="6" fill="${C.orange}" ${INK} stroke-width="5"/></g></g>
    <g class="cone" opacity="0"><path d="M1040 819 L1226 488 L1482 500Z" fill="${C.cream}" opacity=".55"/><path d="M1040 819 L1226 488 M1040 819 L1482 500" ${INK} stroke-width="4" stroke-dasharray="10 10"/></g>
    <g class="ins" opacity="0"><circle r="170" fill="${C.cream}" ${INK} stroke-width="8"/><circle r="170" fill="url(#dotsS)" opacity=".12"/>
      <g class="ic"><g class="ok1">${chip("", C.orange, 170, 150)}</g>
        <g class="bad1" opacity="0">${chip("", C.red, 170, 150, false)}<path d="M-46 -30 l22 22 m0 -22 l-22 22 M24 -30 l22 22 m0 -22 l-22 22" ${INK} stroke-width="7"/><path d="M-16 30 q8 -10 16 0 q8 10 16 0" fill="none" ${INK} stroke-width="5"/></g></g>
      ${sans("the car's sensor", 0, 140, 26, C.ink, "middle", 800)}</g>
    <g class="cl" opacity="0">${cloud("#8f8a99")}</g>
    <g class="bo" opacity="0">${bolt()}</g>
    <rect class="flash" x="-40" y="-40" width="2000" height="1160" fill="#fff" opacity="0"/>
    <g class="graph" opacity="0">${card(-250, -100, 500, 200, C.cream, 10, 5)}${sans("sensor reading", -220, -52, 28, C.ink, "start", 800)}
      <path d="M-220 50 H220" ${INK} stroke-width="3" opacity=".3"/>
      <path class="ln" d="M-220 40 H-40 L-24 40 L-8 -70 L8 80 L24 40 H220" fill="none" stroke="${C.teal}" stroke-width="7" stroke-linejoin="round" pathLength="1" stroke-dasharray="1 1" stroke-dashoffset="1"/>
      <g class="once" opacity="0">${serif("once.", 40, -30, 46, C.red, "start", 700)}</g></g>
    <g transform="translate(1920 0)">
      ${room(820)}
      <g class="note" transform="translate(330 250) rotate(-4)">${card(-210, -120, 420, 230, C.yellow, 6)}
        ${mono("BUG #4471", -180, -60, 32, C.ink, "start", 800)}${sans("wrong reading, once,", -180, -8, 30, C.ink, "start", 600)}${sans("on the highway", -180, 32, 30, C.ink, "start", 600)}${sans("from a customer's car", -180, 72, 24, C.ink, "start", 500)}</g>
      <g transform="translate(640 650) scale(.85)">${board(520, 340)}</g>
      <path d="M880 610 C1000 540 1060 700 1180 620" fill="none" stroke="${C.pink}" stroke-width="16" stroke-linecap="round"/>
      <path d="M880 645 C1000 580 1070 730 1180 655" fill="none" stroke="${C.yellow}" stroke-width="16" stroke-linecap="round"/>
      <path d="M880 680 C1000 625 1080 760 1180 690" fill="none" stroke="${C.sky}" stroke-width="16" stroke-linecap="round"/>
      <g class="bch" transform="translate(1310 650) scale(1.05)">${chip("sensor", C.orange)}</g>
      <g class="fine" opacity="0">${card(1150, 360, 340, 100, C.mint, 12, 5)}${sans("works fine", 1290, 425, 40, C.ink, "middle", 800)}${tick(1440, 405, .9, C.green)}</g>
      <g class="qm" opacity="0">${poster("?", 1700, 640, 260, C.yellow)}</g>
      <g class="cr" opacity="0">${stampArt(["CAN'T", "REPRODUCE"], C.red, 440, 66)}</g>
    </g></g>`,
  draw(t, g, w) {
    const tB = w("Back") - .35, pan = tw(t, tB, tB + .8, E.io);
    T($(".cam", g), -1920 * pan, 0);
    // The drive: scenery streams past, the car bobs along.
    const run = Math.min(t, tB + .8);
    T($(".hills", g), -((run * 70) % 2000), 0);
    $$(".tr", g).forEach((tr, i) => T(tr, ((i * 400 + 2200 - run * 520) % 2400 + 2400) % 2400 - 240, 700));
    T($(".sign", g), 600 - (run - w("highway")) * 520, 700);
    T($(".dash", g), -((run * 1500) % 200), 0);
    const zap = t > w("noise") - .05 && t < w("noise") + 1.1;
    T($(".car", g), 720 + (zap ? wob(twos(t), 7, 6) : 0), 790 + wob(twos(t), 3, 3), 1.6);
    // The storm, and the hit.
    const kc = tw(t, w("bad") - .3, w("bad") + .4);
    T($(".cl", g), lerp(2300, 1180, kc) + wob(t, .3, 12), 130, 1.05); O($(".cl", g), kc);
    O($(".bo", g), t > w("noise") - .08 && t < w("noise") + .4 && Math.floor(t * 20) % 2 === 0 ? 1 : 0);
    T($(".bo", g), 1240, 300, .9, -14);
    O($(".flash", g), t > w("noise") - .05 && t < w("noise") + .07 ? .65 : 0);
    // The magnified sensor.
    const ki = pop(t, w("sensor") - .3, .45);
    O($(".ins", g), ki > 0 ? 1 : 0); T($(".ins", g), 1360, 380, .2 + .8 * ki);
    O($(".cone", g), prog(t, w("sensor") - .1, w("sensor") + .2));
    O($(".ok1", g), zap ? 0 : 1); O($(".bad1", g), zap ? 1 : 0);
    T($(".ic", g), zap ? wob(twos(t), 9, 8) : 0, -12 + (zap ? wob(twos(t), 7, 5, .3) : 0), 1);
    blink($(".ok1", g), t, 2.3);
    // The reading: flat, one spike, flat.
    const kg = pop(t, w("sensor") - .1, .4);
    O($(".graph", g), kg > 0 ? 1 : 0); T($(".graph", g), 420, 200 + (1 - kg) * -320, 1, -2);
    const a = w("sensor"), b = w("highway") + .2, spikeAt = w("noise") - .05;
    const kl = t < spikeAt ? .3 * prog(t, a, spikeAt) : .3 + .7 * prog(t, spikeAt, b);
    $(".ln", g).setAttribute("stroke-dashoffset", (1 - kl).toFixed(3));
    O($(".once", g), pop(t, w("once") - .05));
    // The bench: it works fine there.
    O($(".fine", g), pop(t, w("fine") - .2));
    drawTick($(".fine .tk", g), prog(t, w("fine"), w("fine") + .3));
    blink($(".bch", g), t, 2.6, .4);
    look($(".bch", g), t > w("How") ? 10 : 0, 0);
    O($(".qm", g), pop(t, w("How") - .1));
    T($(".qm", g), 0, (1 - pop(t, w("How") - .1)) * 40);
    stamp($(".cr", g), t, w("test") + .15, 1060, 250, -7);
  },
  sfx: w => [[.0, "whir", .25], [w("bad") - .3, "thunder", .7], [w("sensor") - .3, "pop", .6], [w("noise") - .08, "zap", .9], [w("once") - .05, "tick", .5],
    [w("Back") - .35, "whoosh", .7], [w("fine") - .2, "ding", .5], [w("How") - .1, "boing", .5], [w("test") + .15, "stamp", .9]],
},

/* ------------------------------------------------------------ 4. what testing needs */
{
  name: "need", lead: .4, tail: 1.1,
  tag: "Fig. 4 · What testing actually needs",
  svg: w => `${room(900)}
    <g class="stacks">
      <g class="lab1">${card(380, 230, 480, 120, C.mint, 12, 6)}${sans("tests where", 620, 282, 34, C.ink, "middle", 800)}${sans("the hardware works", 620, 324, 34, C.ink, "middle", 800)}</g>
      ${[...Array(15)].map((_, i) => `<g class="sh1"><rect x="-170" y="-14" width="340" height="28" rx="4" fill="${i % 2 ? C.cream : "#fffaf0"}" ${INK} stroke-width="5"/></g>`).join("")}
      <g class="lab2">${card(1060, 600, 480, 120, C.pink, 12, 6)}${sans("tests where", 1300, 652, 34, C.ink, "middle", 800)}${sans("it fails", 1300, 694, 34, C.ink, "middle", 800)}</g>
      ${[...Array(2)].map((_, i) => `<g class="sh2"><rect x="-170" y="-14" width="340" height="28" rx="4" fill="${C.cream}" ${INK} stroke-width="5"/></g>`).join("")}
      <g class="ring" opacity="0"><ellipse cx="1300" cy="840" rx="290" ry="120" fill="none" stroke="${C.red}" stroke-width="12" stroke-dasharray="40 14" transform="rotate(-4 1300 840)"/>
        ${poster("!", 1660, 820, 170, C.red)}</g>
    </g>
    <g class="needs">
      <g class="hd">${serif("what's needed", 960, 180, 96, C.ink, "middle", 600)}<path d="M720 205 C840 222 1080 196 1200 214" fill="none" stroke="${C.pink}" stroke-width="10" stroke-linecap="round"/></g>
      <g class="n1">${card(-250, -270, 500, 540, C.sky, 16, 7)}
        ${[[-95, -120], [95, -120], [-95, 40], [95, 40]].map(([x, y]) => `<g transform="translate(${x} ${y}) scale(.3)">${board(560, 370, true)}</g>`).join("")}
        ${card(-220, 160, 440, 80, C.cream, 8, 5)}${sans("hardware for everyone", -195, 212, 30, C.ink, "start", 800)}${tick(185, 200, .8)}</g>
      <g class="n2">${card(-250, -270, 500, 540, C.mint, 16, 7)}
        <g transform="translate(0 -60) scale(1.1)">${win("your_program", C.cream)}</g>
        <g transform="translate(120 20)"><rect x="-38" y="-10" width="76" height="62" rx="10" fill="${C.yellow}" ${INK} stroke-width="6"/><path d="M-22 -10 V-34 a22 22 0 0 1 44 0 V-10" fill="none" ${INK} stroke-width="7"/></g>
        ${card(-220, 160, 440, 80, C.cream, 8, 5)}${sans("real program, unchanged", -195, 212, 28, C.ink, "start", 800)}${tick(190, 200, .8)}</g>
      <g class="n3">${card(-250, -270, 500, 540, C.yellow, 16, 7)}
        <g transform="translate(0 -40)">${card(-150, -80, 300, 160, C.cream, 12, 6)}<g class="cap"><ellipse cx="0" cy="-6" rx="88" ry="40" fill="${C.ink}" transform="translate(0 14)"/><ellipse cx="0" cy="-6" rx="88" ry="40" fill="${C.red}" ${INK} stroke-width="6"/></g>
          ${sans("FAIL NOW", 0, 66, 30, C.ink, "middle", 800)}
          <g class="spk" opacity="0">${[0, 1, 2, 3, 4, 5].map(i => `<path d="M${Math.cos(i * 1.05) * 110} ${-10 + Math.sin(i * 1.05) * 60} l${Math.cos(i * 1.05) * 40} ${Math.sin(i * 1.05) * 30}" stroke="${C.ink}" stroke-width="7" stroke-linecap="round"/>`).join("")}</g></g>
        <g class="hand"><path d="M-30 -330 V-120 q0 -30 30 -30 q30 0 30 30 V-330Z" fill="${C.wood}" ${INK} stroke-width="6"/><path d="M-30 -140 h60" ${INK} stroke-width="5"/></g>
        ${card(-220, 160, 440, 80, C.cream, 8, 5)}${sans("fails on command", -195, 212, 30, C.ink, "start", 800)}${tick(185, 200, .8)}
        <g class="same" opacity="0">${sans("↻ the same way, every time", 0, 118, 26, C.ink, "middle", 700)}</g></g>
    </g>`,
  draw(t, g, w) {
    const tB = w("What's") - .35, out = tw(t, tB, tB + .6, E.io);
    T($(".stacks", g), -1950 * out, 0);
    $$(".sh1", g).forEach((s, i) => { const k = pop(t, .1 + i * .07, .3); T(s, 620 + wob(i, .37, 6), 880 - i * 30 - (1 - k) * 500, 1, wob(i, .23, 2)); O(s, k > 0 ? 1 : 0); });
    $$(".sh2", g).forEach((s, i) => { const k = pop(t, w("failure") + i * .2, .3); T(s, 1300, 880 - i * 30 - (1 - k) * 500, 1, wob(i, .3, 2)); O(s, k > 0 ? 1 : 0); });
    O($(".lab1", g), prog(t, .3, .6)); O($(".lab2", g), prog(t, w("failure") - .1, w("failure") + .2));
    O($(".ring", g), prog(t, w("least") - .1, w("least") + .1));
    // What's needed: three cards, ticked as they are said.
    const kn = tw(t, tB + .1, tB + .7, E.io);
    T($(".needs", g), 1950 * (1 - kn), 0);
    [["n1", "hardware", "everyone"], ["n2", "running", "unchanged"], ["n3", "fails", "command"]].forEach(([c, a, b], i) => {
      const k = pop(t, w(a) - .35, .45), x = [360, 960, 1560][i];
      T($("." + c, g), x, 560 + (1 - k) * 700 + wob(t, .3, 3, i), 1, [-2, 1, 2][i] * k); O($("." + c, g), k > 0 ? 1 : 0);
      drawTick($(`.${c} .tk`, g), prog(t, w(b) + .1, w(b) + .4));
    });
    const press = Math.max(0, 1 - Math.abs(t - w("command")) / .18);
    T($(".n3 .hand", g), 0, -260 * (1 - tw(t, w("fails"), w("fails") + .4)) + press * 40);
    T($(".n3 .cap", g), 0, press * 18);
    O($(".n3 .spk", g), t > w("command") && t < w("command") + .5 ? 1 : 0);
    O($(".n3 .same", g), prog(t, w("same") - .1, w("same") + .2));
  },
  sfx: w => [[.1, "flip", .6], [w("failure"), "tick", .4], [w("least") - .1, "boing", .45], [w("What's") - .35, "whoosh", .7],
    [w("hardware") - .35, "pop", .7], [w("running") - .35, "pop", .7], [w("fails") - .35, "pop", .7], [w("command"), "click", 1], [w("command") + .05, "zap", .35],
    [w("everyone") + .1, "tick", .4], [w("unchanged") + .1, "tick", .4], [w("command") + .1, "tick", .4]],
},

/* ------------------------------------------------------------ 5. title */
{
  name: "title", lead: .3, tail: 1.3,
  svg: w => `<g class="rays">${burst(0, 0, 18, C.teal, "#33ab9c", 1500)}</g>
    <rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)" opacity=".5"/>
    <g class="gh">${ghost()}</g>
    ${[[-330, -120], [340, -170], [-260, 90], [300, 60]].map(([x, y], i) => `<path class="spk" d="M0 -30 Q4 -4 30 0 Q4 4 0 30 Q-4 4 -30 0 Q-4 -4 0 -30Z" fill="${C.yellow}" ${INK} stroke-width="4" transform="translate(${960 + x} ${400 + y})"/>`).join("")}
    <g class="ttl">${poster("GhostBoard", 960, 800, 200)}</g>
    <g class="sub">${card(470, 850, 980, 92, C.cream, 10, 5)}${serif("virtual Raspberry Pi hardware for QNX 8.0", 960, 912, 46)}</g>`,
  draw(t, g, w) {
    $(".rays", g).setAttribute("transform", `translate(960 470) rotate(${t * 6})`);
    const k = pop(t, .05, .6);
    T($(".gh", g), 960, lerp(900, 430, k) + wob(t, .6, 12), lerp(.4, 1.25, k), wob(t, .4, 3));
    blink($(".gh", g), t, 2.4, 1.2);
    $$(".spk", g).forEach((s, i) => { const kk = pop(t, .5 + i * .14, .3); s.setAttribute("opacity", kk); s.style.transform = `scale(${.4 + .6 * kk})`; s.style.transformBox = "fill-box"; s.style.transformOrigin = "center"; });
    const tt = w("GhostBoard") - .15;
    T($(".ttl", g), 960 * (1 - pop(t, tt)), 800 * (1 - pop(t, tt)) - 0, pop(t, tt));
    O($(".ttl", g), prog(t, tt, tt + .05));
    O($(".sub", g), prog(t, w("virtual") - .2, w("virtual")));
    T($(".sub", g), 0, (1 - tw(t, w("virtual") - .2, w("virtual") + .2)) * 40);
  },
  sfx: w => [[.05, "whoosh", .8], [w("GhostBoard") - .15, "pop", 1], [w("virtual") - .2, "tick", .5]],
},

/* ------------------------------------------------------------ 4. how it works */
{
  name: "how", lead: .5, tail: .9,
  tag: "Fig. 5 · On QNX, a driver is a process",
  svg: w => `${room(1000)}
    <g class="kern" transform="translate(960 800)"><circle r="104" fill="${C.ink}" transform="translate(9 9)"/><circle r="104" fill="${C.lilac}" ${INK} stroke-width="7"/>
      <circle r="104" fill="url(#dots)" opacity=".18"/>${serif("QNX", 0, -6, 52, C.ink, "middle", 700)}${sans("microkernel", 0, 34, 25, C.ink, "middle", 600)}</g>
    <path class="route" d="M600 470 C700 760 860 780 870 780 M1050 780 C1100 780 1240 760 1330 470" fill="none" ${INK} stroke-width="5" stroke-dasharray="4 14" opacity=".55"/>
    <g class="prog" transform="translate(470 390) scale(1.2)">${win("your program", C.cream)}</g>
    ${mono("MsgSend()", 560, 640, 26, C.ink, "start", 700)}${mono("MsgReply()", 1240, 640, 26, C.ink, "start", 700)}
    <g class="drv" transform="translate(1460 400)">${win("i2c driver", C.yellow)}</g>
    <g class="gdrv" transform="translate(1460 -300)">${win("ghost i2c", C.mint).replace(/fill="#fbf6ea"/g, `fill="${C.mint}"`)}
      <path d="M-140 100 q23 36 47 0 q23 -32 47 0 q23 36 46 0 q23 -32 47 0 q23 36 47 0 q23 -32 46 0" fill="${C.mint}" ${INK} stroke-width="6"/></g>
    <g class="path" transform="translate(1460 160)">${card(-130, -40, 260, 66, C.cream, 8, 5)}${mono("/dev/i2c1", 0, 6, 32, C.ink, "middle", 800)}</g>
    <g class="gh" transform="translate(2300 160)">${ghost()}</g>
    <g class="env">${envelope()}</g><g class="env2">${envelope(C.yellow)}</g>
    <g class="pi" transform="translate(1610 850) scale(.42)"><g class="real">${board()}</g><g class="vir" opacity="0">${board(560, 370, true)}</g></g>
    <path class="piw" d="M1460 500 C1460 640 1560 700 1560 760" fill="none" stroke="${C.pink}" stroke-width="10" stroke-linecap="round"/>
    <g class="think" opacity="0" transform="translate(250 150)">${card(-150, -60, 300, 110, C.cream, 40, 5)}${serif("all as usual", 0, 8, 38)}
      <circle cx="120" cy="80" r="14" fill="${C.cream}" ${INK} stroke-width="5"/><circle cx="150" cy="112" r="9" fill="${C.cream}" ${INK} stroke-width="4"/></g>`,
  draw(t, g, w) {
    const tSwap = w("swaps") - .3, tTell = w("Your") - .1;
    const kp = Math.max(0, 1 - Math.abs(t - w("built") - .1) / .4);
    T($(".kern", g), 960, 800, 1 + .16 * kp);
    // Messages: the program sends, the driver replies, all along.
    const cyc = 1.9, ph = (t % cyc) / cyc;
    const send = $(".env", g), reply = $(".env2", g), route = $(".route", g);
    const L = route.getTotalLength ? route.getTotalLength() : 1;
    if (t > .3) {
      const a = route.getPointAtLength(L * E.io(clamp(ph * 1.6)));
      T(send, a.x, a.y, ph < .62 ? 1 : 0, wob(t, 2, 6));
      const b = route.getPointAtLength(L * (1 - E.io(clamp((ph - .45) * 1.8))));
      T(reply, b.x, b.y, ph > .45 && ph < .99 ? .85 : 0, wob(t, 2, -6));
    } else { T(send, 0, 0, 0); T(reply, 0, 0, 0); }
    // The ghost flies in, lifts the driver away, and drops its own in.
    const gIn = tw(t, tSwap - .5, tSwap + .2), lift = tw(t, tSwap + .3, tSwap + 1.1, E.io), drop = pop(t, tSwap + 1.1, .5);
    T($(".gh", g), lerp(2300, 1460, gIn) + lift * 600, lerp(160, -70, gIn) - lift * 400 + wob(t, .7, 10), .62, -8 * gIn);
    T($(".drv", g), 1460 + lift * 600, 400 - lift * 680, 1.2, 14 * lift);
    T($(".gdrv", g), 1460, lerp(-300, 400, drop), 1.2);
    O($(".real", g), 1 - tw(t, tSwap + 1.1, tSwap + 1.6));
    O($(".vir", g), tw(t, tSwap + 1.1, tSwap + 1.6));
    const hl = prog(t, w("device") - .2, w("device")) * (1 - prog(t, w("device") + 1.2, w("device") + 1.6));
    T($(".path", g), 1460, 205, 1 + .15 * hl, wob(t, .8, 3));
    [".prog", ".drv", ".gdrv"].forEach((s, i) => blink($(s, g), t, 2.7, i));
    look($(".prog", g), t > tTell ? 9 : 0, t > tTell ? -4 : 0);
    O($(".think", g), pop(t, tTell + .3));
    T($(".think", g), 250, 150 + (1 - pop(t, tTell + .3)) * 30);
  },
  sfx: w => [[.5, "whoosh", .4], [w("swaps") - .7, "whoosh", .8], [w("swaps") + .8, "pop"], [w("device") - .2, "tick", .6], [w("Your") + .2, "pop", .6]],
},

/* ------------------------------------------------------------ 5. real QNX */
screenScene("proof", "/docs/demo/index.html?replay=qnx-proof&render&term=370", {
  lead: .5, tail: 1.0, screen: { from: .2, speed: 1.6, vw: 1280, vh: 720 },
  tag: { text: "Real QNX 8.0 session · QEMU · 11 Dec 2026" },
  svg: w => monitor() + `<g class="qm" opacity="0">${card(1450, 830, 430, 120, C.yellow, 10, 5)}${sans("QEMU virtual machine", 1665, 882, 32, C.ink, "middle", 800)}${sans("no board attached", 1665, 924, 28, C.ink, "middle", 600)}</g>`,
  draw(t, g, w) { const k = pop(t, w("QEMU") - .15); O($(".qm", g), k > 0 ? 1 : 0); T($(".qm", g), (1 - k) * 500, 0, 1, -2 * k); },
  sfx: w => [[0, "whoosh", .5], [w("QEMU") - .15, "pop", .6]],
}),

/* ------------------------------------------------------------ 6. it all runs */
{
  name: "stats", lead: .45, tail: 1.2,
  svg: w => `<g class="rays">${burst(0, 0, 20, C.orange, "#f28d5e", 1500)}</g><rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)" opacity=".45"/>
    <g class="big">${poster("31", 470, 640, 420)}${poster("/31", 860, 640, 200, C.yellow)}
      ${card(130, 700, 820, 96, C.cream, 10, 5)}${serif("of QNX's hardware samples run, unmodified", 540, 762, 40)}</g>
    <g class="tiles">${[...Array(31)].map((_, i) => { const x = 1100 + (i % 6) * 118, y = 170 + Math.floor(i / 6) * 118;
      return `<g class="tile" transform="translate(${x} ${y})"><rect x="-48" y="-48" width="96" height="96" rx="12" fill="${C.ink}" transform="translate(6 6)"/>
        <rect class="tbg" x="-48" y="-48" width="96" height="96" rx="12" fill="${C.cream}" ${INK} stroke-width="5"/>
        <path d="M-48 -26 H48" ${INK} stroke-width="4"/><circle cx="-34" cy="-37" r="4" fill="${C.red}"/><circle cx="-22" cy="-37" r="4" fill="${C.yellow}"/>
        ${tick(0, 8, .95, C.ink)}</g>`; }).join("")}</g>`,
  draw(t, g, w) {
    $(".rays", g).setAttribute("transform", `translate(600 560) rotate(${t * 7})`);
    const tA = w("31") - .2;
    T($(".big", g), 0, (1 - pop(t, tA, .5)) * 700);
    $$(".tile", g).forEach((el, i) => {
      const a = w("31") + .1 + i * .045, k = pop(t, a, .3), x = 1100 + (i % 6) * 118, y = 170 + Math.floor(i / 6) * 118;
      T(el, x, y, .3 + .7 * k); O(el, k > 0 ? 1 : 0);
      const done = prog(t, w("samples") + i * .03, w("samples") + i * .03 + .2);
      $(".tbg", el).setAttribute("fill", done > .5 ? C.green : C.cream);
      drawTick($(".tk", el), done);
      $(".tk", el).setAttribute("stroke", C.cream);
    });
  },
  sfx: w => [[w("31") - .2, "whoosh", .6], ...[...Array(8)].map((_, i) => [w("samples") + i * .12, "tick", .35]), [w("samples") + 1.2, "ding", .5]],
},

/* ------------------------------------------------------------ 7. the phone */
{
  name: "phone", lead: 2.2, tail: 1.3,
  tag: { text: "Real footage · a phone driving QNX 8.0" },
  screen: { frames: "phone", count: 420, x: 530, y: 96, w: 1330, h: 752, from: 0 },
  under: () => `${room(960)}<rect x="500" y="66" width="1390" height="812" rx="6" fill="${C.ink}" transform="translate(14 14)"/>`,
  svg: w => `<path fill-rule="evenodd" d="M500 66 h1390 v812 h-1390Z M530 96 v752 h1330 v-752Z" fill="${C.cream}" ${INK} stroke-width="6"/>
    <rect x="530" y="96" width="1330" height="752" fill="none" ${INK} stroke-width="4"/>
    <rect x="440" y="40" width="170" height="54" fill="${C.yellow}" opacity=".85" transform="rotate(-28 525 67)"/><rect x="1790" y="840" width="170" height="54" fill="${C.yellow}" opacity=".85" transform="rotate(-28 1875 867)"/>
    <g class="l1" opacity="0">${card(40, 130, 420, 150, C.cream, 10, 5)}${sans("behind: a laptop", 250, 186, 32, C.ink, "middle", 800)}${sans("running QNX 8.0 and", 250, 226, 27, C.ink, "middle", 500)}${sans("QNX's own samples", 250, 260, 27, C.ink, "middle", 500)}</g>
    <g class="l2" opacity="0">${card(40, 350, 420, 130, C.yellow, 10, 5)}${sans("tilt the phone:", 250, 404, 34, C.ink, "middle", 800)}${sans("QNX's IMU sample reads it", 250, 448, 27, C.ink, "middle", 500)}</g>
    <g class="a2">${arrow(470, 420, 600, 470, -30, C.ink, 8)}</g>
    <g class="l3" opacity="0">${card(40, 560, 420, 130, C.yellow, 10, 5)}${sans("cover the camera:", 250, 614, 34, C.ink, "middle", 800)}${sans("the light sensor reads 0 lx", 250, 658, 27, C.ink, "middle", 500)}</g>`,
  draw(t, g, w) {
    O($(".l1", g), pop(t, .8)); O($(".l2", g), pop(t, w("Tilt") - .2)); O($(".l3", g), pop(t, w("Cover") - .1));
    T($(".l1", g), 0, (1 - pop(t, .8)) * -30); T($(".l2", g), (1 - pop(t, w("Tilt") - .2)) * -500, 0); T($(".l3", g), (1 - pop(t, w("Cover") - .1)) * -500, 0);
    drawArrow($(".a2", g), tw(t, w("Tilt"), w("Tilt") + .4));
  },
  sfx: w => [[.8, "pop", .5], [w("Tilt") - .2, "pop", .6], [w("Cover") - .1, "pop", .6]],
},

/* ------------------------------------------------------------ 8. a bit flip */
{
  name: "zap", lead: .35, tail: .55,
  tag: "Fig. 6 · The bad day, on command",
  svg: w => `<rect x="-40" y="-40" width="2000" height="1160" fill="${C.paper}"/><rect x="-40" y="-40" width="2000" height="1160" fill="url(#dotsS)" opacity=".14"/>
    <path d="M-40 640 C300 560 520 720 960 640 S1600 560 1960 640" fill="none" stroke="${C.ink}" stroke-width="40" stroke-linecap="round"/>
    <path d="M-40 640 C300 560 520 720 960 640 S1600 560 1960 640" fill="none" stroke="${C.orange}" stroke-width="28" stroke-linecap="round"/>
    <g class="bits">${"10110110".split("").map((b, i) => `<g class="bit" data-b="${b}"><rect x="-44" y="-50" width="88" height="100" rx="14" fill="${C.ink}" transform="translate(6 6)"/>
      <rect class="bb" x="-44" y="-50" width="88" height="100" rx="14" fill="${C.cream}" ${INK} stroke-width="6"/>
      <text class="bt" x="0" y="20" text-anchor="middle" style="font:64px Anton;fill:${C.ink}">${b}</text></g>`).join("")}</g>
    <g class="cl" transform="translate(960 170)">${cloud("#b8b2a4")}</g>
    <g class="bo" opacity="0" transform="translate(960 380) scale(1.3)">${bolt()}</g>
    <rect class="flash" width="1920" height="1080" fill="#fff" opacity="0"/>
    <g class="flip" opacity="0">${serif("1 → 0", 1350, 400, 88, C.red, "middle", 700)}</g>`,
  draw(t, g, w) {
    const tz = w("bit") - .1;
    $$(".bit", g).forEach((b, i) => {
      const x = ((i * 230 + (t < tz ? t : tz + (t - tz) * .2) * 260) % 1840) - 0, u = x / 1920;
      const y = 640 + Math.sin(u * Math.PI * 2) * -40 - 70 + wob(twos(t), 2, 4, i * .3);
      const hit = i === 3 && t > tz;
      T(b, x, y + (hit ? wob(twos(t), 6, 6) : 0), 1, hit ? wob(twos(t), 4, 10) : wob(t, .8, 4, i * .2));
      $(".bt", b).textContent = hit ? "0" : b.dataset.b;
      $(".bb", b).setAttribute("fill", hit ? C.red : C.cream);
      $(".bt", b).style.fill = hit ? C.cream : C.ink;
    });
    const bit3 = $$(".bit", g)[3];
    T($(".cl", g), 960 + wob(t, .4, 30), 170);
    O($(".bo", g), t > tz - .05 && t < tz + .35 && Math.floor(t * 20) % 2 === 0 ? 1 : 0);
    O($(".flash", g), t > tz && t < tz + .12 ? .7 : 0);
    O($(".flip", g), pop(t, tz + .2));
  },
  sfx: w => [[w("bad") - .1, "thunder", .45], [w("bit") - .1, "zap", 1]],
},

/* ------------------------------------------------------------ 9. noise on QNX */
screenScene("noise", "/docs/demo/index.html?replay=sht3x-noise&render&term=330", {
  lead: .25, tail: 1.5, screen: { keys: w => [[0, 7.0], [w("8") - .15, 8.9], [w.dur(), 14.6]] },
  tag: { text: "Real QNX 8.0 session · QEMU · 10 Dec 2026" },
  svg: w => monitor() + `<g class="th" opacity="0">${thermo()}</g><g class="th30" opacity="0">${card(1610, 610, 250, 90, C.cream, 10, 5)}${sans("really 30 °C", 1735, 667, 34, C.ink, "middle", 800)}</g>
    <g class="cmd" opacity="0">${card(1150, 840, 720, 84, C.ink, 10, 5)}${mono("$ tools/ghost fault climate bitflip 0.5", 1510, 895, 28, C.yellow, "middle", 700)}</g>
    <g class="fix" opacity="0">${stampArt(["CAUGHT"], C.green, 330, 96)}</g>`,
  draw(t, g, w) {
    const k = pop(t, w("30-degree") - .3) * (1 - prog(t, w("caught") - .5, w("caught") - .2));
    T($(".th", g), 1760, 880 - 120 * k, .75, -8); O($(".th", g), k);
    O($(".th30", g), k);
    const kc = pop(t, w("command") - .35);
    O($(".cmd", g), kc > 0 ? 1 : 0); T($(".cmd", g), (1 - kc) * 900, 0);
    stamp($(".fix", g), t, w("caught") - .05, 1560, 300, 8);
  },
  sfx: w => [[w("30-degree") - .3, "pop", .7], [w("caught") - .05, "stamp", .9], [w("command") - .35, "whoosh", .4]],
}),

/* ------------------------------------------------------------ 10. crash */
screenScene("crash", "/docs/demo/index.html?replay=crash&render&term=330", {
  lead: .4, tail: 1.3, screen: { from: 4.5, speed: 1.0 },
  tag: { text: "Real QNX 8.0 session · QEMU · 10 Dec 2026" },
  svg: w => monitor() + `<g class="ko" opacity="0">${stampArt(["kill -9"], C.red, 330, 70)}</g>
    <g class="bugs" opacity="0">${card(1460, 760, 400, 150, C.yellow, 12, 6)}<g transform="translate(1530 835) scale(.8)">${bug()}</g><g transform="translate(1640 835) scale(.8) rotate(14)">${bug(C.orange)}</g>
      ${sans("+2 bugs", 1780, 830, 42, C.ink, "middle", 800)}${sans("I2C library", 1780, 870, 24, C.ink, "middle", 600)}</g>`,
  draw(t, g, w) {
    stamp($(".ko", g), t, w("Kill"), 1540, 210, -7);
    O($(".ko", g), $(".ko", g).getAttribute("opacity") * (1 - prog(t, w("restarts") + .2, w("restarts") + .5)));
    const k = pop(t, w("two") - .2);
    O($(".bugs", g), k); T($(".bugs", g), 0, (1 - k) * 200);
  },
  sfx: w => [[w("Kill"), "stamp", .9], [w("restarts") + .1, "shimmer", .5], [w("two") - .2, "pop", .8]],
}),

/* ------------------------------------------------------------ 11. unreleased stepper */
screenScene("stepper", "/docs/demo/index.html?replay=stepper-backwards&render", {
  lead: .4, tail: 1.6, screen: { from: .6, speed: 1.1, delay: 2.6, vw: 1600, vh: 900 },
  tag: { text: "Real QNX 8.0 session · QEMU · 11 Dec 2026" },
  svg: w => monitor() + `<g class="un" opacity="0">${stampArt(["NOT YET", "RELEASED"], C.red, 440, 70)}</g>
    <g class="lab" opacity="0">${card(1560, 700, 320, 150, C.cream, 12, 6)}${sans("asked: back ⟲", 1720, 760, 32, C.ink, "middle", 800)}${sans("did: forward first ⟳", 1720, 805, 28, C.red, "middle", 700)}</g>`,
  draw(t, g, w) {
    stamp($(".un", g), t, w("released") - .2, 960, 470, -9);
    O($(".un", g), $(".un", g).getAttribute("opacity") * (1 - prog(t, w("This") - .3, w("This"))));
    const k = pop(t, w("lurches") - .2);
    O($(".lab", g), k); T($(".lab", g), (1 - k) * 300, 0);
  },
  sfx: w => [[w("released") - .2, "stamp", .9], [w("lurches") - .2, "pop", .7]],
}),

/* ------------------------------------------------------------ 13. findings */
{
  name: "findings", lead: .35, tail: 1.3,
  svg: w => `<g class="rays">${burst(0, 0, 18, C.pink, "#ec77a0", 1500)}</g><rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)" opacity=".45"/>
    ${[...Array(14)].map((_, i) => { const a = i / 14 * Math.PI * 2 - Math.PI / 2; return `<g class="bg" data-x="${960 + Math.cos(a) * 560}" data-y="${480 + Math.sin(a) * 330}" data-r="${a * 180 / Math.PI + 90}">${bug(i % 3 ? C.red : C.orange)}<g class="star" opacity="0"><path d="M0 -84 l10 20 22 3 -16 15 4 22 -20 -11 -20 11 4 -22 -16 -15 22 -3Z" fill="${C.yellow}" ${INK} stroke-width="4"/></g></g>`; }).join("")}
    <g class="n">${poster("14", 960, 560, 400)}</g>
    <g class="d">${card(700, 600, 520, 90, C.cream, 10, 5)}${serif("defects found", 960, 662, 50, C.ink, "middle", 600)}</g>
    <g class="s7" opacity="0">${card(690, 715, 540, 90, C.yellow, 10, 5)}${sans("7 caught before release", 960, 775, 40, C.ink, "middle", 800)}</g>
    <g class="z0" opacity="0">${card(740, 825, 440, 90, C.green, 10, 5)}${sans("boards needed: 0", 960, 885, 40, C.cream, "middle", 800)}</g>`,
  draw(t, g, w) {
    $(".rays", g).setAttribute("transform", `translate(960 480) rotate(${-t * 6})`);
    const k = pop(t, w("Fourteen") - .25, .5);
    T($(".n", g), 960 * (1 - k), 560 * (1 - k), k);
    O($(".d", g), prog(t, w("defects"), w("defects") + .2));
    $$(".bg", g).forEach((b, i) => {
      const kk = pop(t, w("Fourteen") + i * .07, .3);
      T(b, +b.dataset.x + wob(twos(t), 1.3, 4, i), +b.dataset.y + wob(twos(t), 1.1, 4, i * .7), .9 * kk, +b.dataset.r + wob(t, 1.5, 8, i * .2));
      O($(".star", b), i % 2 === 0 && t > w("Seven") + i * .04 ? 1 : 0);
    });
    const k7 = pop(t, w("Seven") - .1);
    O($(".s7", g), k7); T($(".s7", g), 0, (1 - k7) * 60);
    const k0 = pop(t, w("not") - .1);
    O($(".z0", g), k0); T($(".z0", g), 0, (1 - k0) * 60);
  },
  sfx: w => [[w("Fourteen") - .25, "pop"], ...[...Array(7)].map((_, i) => [w("Fourteen") + i * .14, "tick", .3]), [w("Seven") - .1, "ding", .7], [w("not") - .1, "pop", .8]],
},

/* ------------------------------------------------------------ 12. sent to QNX */
{
  name: "prs", lead: .45, tail: .9,
  tag: "Fig. 7 · Reported to QNX, on GitHub",
  svg: w => `${room(990)}
    <g class="p1"><rect x="-353" y="-224" width="706" height="448" fill="${C.ink}" transform="translate(12 12)"/><image href="/build/video/proof/prs_c.png" x="-353" y="-224" width="706" height="448"/>
      <rect x="-353" y="-224" width="706" height="448" fill="none" ${INK} stroke-width="6"/><rect x="-80" y="-250" width="160" height="46" fill="${C.yellow}" opacity=".85"/></g>
    <g class="cnt" opacity="0">${card(-200, -70, 400, 140, C.yellow, 12, 6)}${poster("6", -120, 50, 120, C.cream)}${sans("pull requests", 30, -6, 34, C.ink, "middle", 800)}${sans("+ 3 issues", 30, 40, 34, C.ink, "middle", 600)}</g>
    <g class="p2"><rect x="-450" y="-103" width="900" height="206" fill="${C.ink}" transform="translate(12 12)"/><image href="/build/video/proof/reply.png" x="-450" y="-103" width="900" height="206"/>
      <rect x="-450" y="-103" width="900" height="206" fill="none" ${INK} stroke-width="6"/><rect class="hl" x="-438" y="55" width="0" height="34" fill="${C.yellow}" opacity=".5"/><rect x="330" y="-125" width="150" height="44" fill="${C.yellow}" opacity=".85" transform="rotate(12 405 -103)"/></g>
    <g class="p3"><rect x="-450" y="-93" width="900" height="185" fill="${C.ink}" transform="translate(12 12)"/><image href="/build/video/proof/merged.png" x="-450" y="-93" width="900" height="185"/>
      <rect x="-450" y="-93" width="900" height="185" fill="none" ${INK} stroke-width="6"/><rect class="hl2" x="-308" y="-15" width="0" height="30" fill="${C.yellow}" opacity=".5"/></g>
    <g class="mg" opacity="0">${stampArt(["MERGED", "FIXED"], C.green, 330, 70)}</g>
    ${[0, 1, 2].map(i => `<g class="plane"><path d="M-60 0 L60 -26 L10 30 Z M60 -26 L-6 10 L10 30" fill="${C.cream}" ${INK} stroke-width="5"/></g>`).join("")}`,
  draw(t, g, w) {
    const k1 = pop(t, .1, .5);
    T($(".p1", g), lerp(-600, 480, k1), 400, 1.18, -3);
    $$(".plane", g).forEach((p, i) => { const k = prog(t, .3 + i * .35, 1.5 + i * .35); T(p, lerp(-100, 2100, E.io(k)), 260 + i * 60 - Math.sin(k * Math.PI) * 160, 1, -10 + 25 * k); O(p, k > 0 && k < 1 ? 1 : 0); });
    const kc = pop(t, w("six") - .2);
    T($(".cnt", g), 600, 830, kc, -4); O($(".cnt", g), kc > 0 ? 1 : 0);
    const k2 = pop(t, w("Their") - .25, .5);
    T($(".p2", g), lerp(2400, 1390, k2), 250, 1.07, 2);
    $(".hl", g).setAttribute("width", (285 * tw(t, w("thanks") - .05, w("review"))).toFixed(0));
    const k3 = pop(t, w("merged") - .4, .5);
    T($(".p3", g), lerp(2400, 1400, k3), 640, 1.07, -1.5);
    $(".hl2", g).setAttribute("width", (440 * tw(t, w("throttle") - .1, w("throttle") + .4)).toFixed(0));
    stamp($(".mg", g), t, w("fixed") - .1, 1700, 870, -8);
  },
  sfx: w => [[.1, "whoosh", .6], [.4, "whoosh", .4], [w("six") - .2, "pop"], [w("Their") - .25, "whoosh", .6], [w("merged") - .4, "whoosh", .6], [w("fixed") - .1, "stamp"]],
},

/* ------------------------------------------------------------ 16. can it be trusted? */
{
  name: "truth", lead: .4, tail: 1.7,
  tag: "Fig. 8 · Checked against real chips",
  svg: w => `<rect x="-40" y="-40" width="2000" height="1160" fill="${C.paper}"/><rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)"/>
    <g class="q1"><g class="gh">${ghost()}</g><g class="qm">${poster("?", 0, 0, 300, C.yellow)}</g>
      <g class="lens"><circle r="100" fill="${C.sky}" opacity=".35"/><circle r="100" fill="none" ${INK} stroke-width="13"/><path d="M72 72 L180 180" ${INK} stroke-width="28"/></g></g>
    <g class="chips">
      <rect x="-40" y="-40" width="2000" height="1160" fill="${C.paper}"/><rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)"/>
      ${sans("A REAL CHIP, RECORDED", 260, 250, 34, C.ink, "start", 800)}${sans("GHOSTBOARD'S MODEL", 260, 560, 34, C.ink, "start", 800)}
      <path class="wave" d="${(() => { let d = "M260 330"; const bits = "0110011110100010111001000100100001111111111010011"; for (const b of bits) { const ny = b === "1" ? 300 : 360; d += ` V${ny} h28`; } return d; })()}" fill="none" stroke="${C.teal}" stroke-width="6" stroke-linejoin="round" pathLength="1" stroke-dasharray="1 1" stroke-dashoffset="1"/>
      ${["67", "A2", "E4", "48", "7F", "E9"].map((b, i) => `<g class="b1"><rect x="${260 + i * 160}" y="390" width="140" height="96" rx="10" fill="${i === 2 || i === 5 ? C.orange : C.cream}" ${INK} stroke-width="5"/>${mono(b, 330 + i * 160, 458, 54, C.ink, "middle", 800)}</g>`).join("")}
      ${["67", "A2", "E4", "48", "7F", "E9"].map((b, i) => `<g class="b2"><rect x="${260 + i * 160}" y="600" width="140" height="96" rx="10" fill="${i === 2 || i === 5 ? C.orange : C.mint}" ${INK} stroke-width="5"/>${mono(b, 330 + i * 160, 668, 54, C.ink, "middle", 800)}</g>`).join("")}
      <g class="eq">${poster("=", 1300, 600, 260, C.yellow)}</g>
      <g class="sev">${card(1360, 300, 420, 300, C.cream, 14, 6)}${poster("7/7", 1570, 470, 150, C.teal)}${sans("recordings match,", 1570, 530, 30, C.ink, "middle", 700)}${sans("byte for byte", 1570, 568, 30, C.ink, "middle", 700)}</g>
      ${sans("SHT31 temperature sensor · 6 bytes · orange: checksums computed by the real chip", 260, 770, 26, C.ink, "start", 500)}
      ${sans("7 logic-analyzer recordings of real chips, from the sigrok project, replayed against GhostBoard's models", 260, 810, 26, C.ink, "start", 500)}
    </g>`,
  draw(t, g, w) {
    // Can a virtual board be trusted? The ghost, under the magnifying glass.
    const kg = pop(t, 0, .5);
    T($(".gh", g), 800, 560 + wob(t, .6, 10), 1.45 * kg, wob(t, .4, 3));
    blink($(".gh", g), t, 2.2);
    look($(".gh", g), lerp(-14, 14, prog(t, .3, w("trusted") + .3)), 4);
    const kq = pop(t, w("trusted") - .25);
    T($(".qm", g), 1240, 520, kq, 8 * kq); O($(".qm", g), kq > 0 ? 1 : 0);
    T($(".lens", g), lerp(520, 1060, tw(t, .2, w("trusted") + .4, E.io)), 470 + wob(t, .7, 14), 1, -10);
    // We checked: the real chip's bytes, and the model's.
    const tB = w("Its") - .35;
    T($(".chips", g), 0, 1080 * (1 - tw(t, tB, tB + .55, E.io)));
    $(".wave", g).setAttribute("stroke-dashoffset", (1 - tw(t, tB + .4, w("recordings"), E.lin)).toFixed(3));
    $$(".b2", g).forEach((b, i) => O(b, prog(t, w("chips") + i * .09, w("chips") + i * .09 + .05)));
    $$(".b1", g).forEach((b, i) => O(b, prog(t, w("recordings") + i * .09, w("recordings") + i * .09 + .05)));
    O($(".eq", g), prog(t, w("real") - .1, w("real")));
    const k7 = pop(t, w("byte") - .3);
    T($(".sev", g), 1570 * (1 - k7), 450 * (1 - k7), k7, 3 * k7);
  },
  sfx: w => [[0, "pop", .6], [w("trusted") - .25, "boing", .5], [w("Its") - .35, "whoosh", .6], ...[...Array(6)].map((_, i) => [w("chips") + i * .09, "tick", .3]), [w("byte") - .3, "ding", .7]],
},

/* ------------------------------------------------------------ 14. one level lower */
{
  name: "pi4", lead: .45, tail: .9,
  tag: "Fig. 9 · QNX's own Pi 4 driver, on GhostBoard's chip",
  screen: { src: "/tools/video/cards.html?card=pi4", x: MON.x, y: MON.y, w: MON.w, h: MON.h, vw: 1440, vh: 810, from: 2.0, speed: 1.5 },
  svg: w => `<g class="cake">${room(1000)}
      ${[["your program", "QNX's light sensor sample", C.cream, 210], ["QNX 8.0", "the OS, unchanged", C.lilac, 390], ["i2c-bcm2711", "QNX's own Raspberry Pi 4 I2C driver, from QNX's BSP", C.yellow, 570], ["BCM2711 I2C controller", "GhostBoard's model, from Broadcom's datasheet", C.mint, 750]].map(([a, b, f, y], i) =>
        `<g class="ly" data-i="${i}">${card(430, y - 70, 1060, 140, f, 16, 6)}${sans(a, 480, y - 6, 46, C.ink, "start", 800)}${sans(b, 480, y + 40, 28, C.ink, "start", 500)}</g>`).join("")}
      <g class="badge" opacity="0">${stampArt(["UNCHANGED"], C.teal, 330, 54)}</g>
      <g class="gh">${ghost()}</g></g>
    <g class="mon">${monitor()}</g>
    <g class="ok" opacity="0">${card(1480, 830, 400, 120, C.green, 12, 6)}${poster("12/12", 1610, 915, 76, C.cream)}${sans("I2C samples", 1785, 885, 26, C.cream, "middle", 800)}${sans("pass", 1785, 920, 26, C.cream, "middle", 800)}</g>`,
  draw(t, g, w) {
    const tMon = w("All") - 1.0;
    // The ghost dives down through the layers, to the chip.
    const k = tw(t, .2, w("model"), E.io);
    T($(".gh", g), 1640 + wob(t, .6, 14), lerp(150, 760, k), .55, wob(t, .5, 5));
    blink($(".gh", g), t, 2.2);
    $$(".ly", g).forEach((l, i) => { const on = [0, w("QNX's"), w("Raspberry") - .2, w("model") - .2][i]; T(l, 0, (1 - pop(t, i * .12, .35)) * 60); O(l, prog(t, i * .12, i * .12 + .15) * (t > on ? 1 : .55)); });
    stamp($(".badge", g), t, w("unchanged") - .15, 1330, 600, -8);
    this.screen.delay = tMon;
    const km = tw(t, tMon, tMon + .55, E.io);
    T($(".mon", g), 0, (1 - km) * 1100);
    const glass = $(".glass", this.el);
    glass.style.transform = `translateY(${((1 - km) * 1100).toFixed(1)}px)`;
    glass.style.visibility = km > 0 ? "visible" : "hidden";
    O($(".cake", g), 1 - prog(t, tMon + .5, tMon + .6));
    const ko = pop(t, w("pass") - .25);
    O($(".ok", g), ko); T($(".ok", g), (1 - ko) * 300, 0);
  },
  sfx: w => [[.2, "whoosh", .5], [w("unchanged") - .15, "stamp", .8], [w("All") - 1.0, "whoosh", .7], [w("pass") - .25, "ding", .8]],
},

/* ------------------------------------------------------------ 15. two faults in QNX's driver */
screenScene("pi4run", "/docs/demo/index.html?replay=pi4-driver&render&term=330", {
  lead: .35, tail: 1.7, screen: { keys: w => [[0, 5.1], [w("broke"), 5.8], [w("success") - .25, 9.3], [w("error.") - .6, 15.95], [w("room.") + 2.1, 19.25]] },
  tag: { text: "Real QNX 8.0 session · QNX's Pi 4 driver · 13 Dec 2026" },
  svg: w => monitor() + `<g class="f1" opacity="0">${card(1500, 720, 380, 120, C.yellow, 12, 6)}${sans("reports success,", 1690, 772, 32, C.ink, "middle", 800)}${sans("returns an old reading", 1690, 812, 26, C.ink, "middle", 600)}</g>
    <g class="f2" opacity="0">${card(1500, 720, 380, 120, C.pink, 12, 6)}${sans("a good read,", 1690, 772, 32, C.ink, "middle", 800)}${sans("reported as an error", 1690, 812, 26, C.ink, "middle", 600)}</g>
    <g class="fx" opacity="0">${stampArt(["CAUGHT", "NO PI NEEDED"], C.green, 440, 70)}</g>`,
  draw(t, g, w) {
    const k1 = pop(t, w("success") - .2) * (1 - prog(t, w("turned") - .3, w("turned"))), k2 = pop(t, w("error") - .3);
    O($(".f1", g), k1); T($(".f1", g), (1 - k1) * 200, 0, 1, -2);
    O($(".f2", g), k2); T($(".f2", g), (1 - k2) * 200, 0, 1, 2);
    stamp($(".fx", g), t, w("Two") - .05, 900, 330, -6);
  },
  sfx: w => [[w("success") - .2, "pop", .7], [w("error") - .3, "pop", .7], [w("Two") - .05, "stamp", .9]],
}),

/* ------------------------------------------------------------ 16. why it matters */
{
  name: "why", lead: .45, tail: 1.5,
  tag: "Fig. 10 · Who it is for",
  svg: w => `<rect x="-40" y="-40" width="2000" height="1160" fill="${C.paper}"/><rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)"/>
    ${[360, 960, 1560].map((x, i) => `<g class="slot" transform="translate(${x} 500) rotate(${[-2, 1.5, -1][i]})"><rect x="-280" y="-330" width="560" height="640" rx="14" fill="none" stroke="${C.ink}" stroke-width="5" stroke-dasharray="22 16" opacity=".35"/><text x="0" y="55" text-anchor="middle" style="font:170px Anton;fill:none;stroke:${C.ink};stroke-width:4px;stroke-dasharray:14 10" opacity=".3">${i + 1}</text></g>`).join("")}
    <g class="pn" data-x="360">${card(-280, -330, 560, 640, C.sky, 14, 7)}
      <g transform="translate(-90 -40) scale(.9)">${car()}</g><g transform="translate(150 -70) scale(.75)">${arm()}</g>
      <g transform="translate(20 150) scale(.32)">${board(560, 370, true)}</g>
      ${card(-250, 220, 500, 70, C.cream, 8, 5)}${sans("test before the boards exist", 0, 266, 30, C.ink, "middle", 800)}</g>
    <g class="pn" data-x="960">${card(-280, -330, 560, 640, C.yellow, 14, 7)}
      ${card(-180, -270, 360, 450, C.cream, 10, 6)}<rect x="-60" y="-292" width="120" height="44" rx="8" fill="${C.grey}" ${INK} stroke-width="5"/>
      ${["unplugged sensor", "electrical noise", "driver crash", "stuck clock", "late thread"].map((x, i) => `${sans(x, -130, -175 + i * 78, 30, C.ink, "start", 600)}<g class="ck">${tick(140, -186 + i * 78, .7, C.green)}</g>`).join("")}
      ${card(-250, 220, 500, 70, C.cream, 8, 5)}${sans("rehearse the failures", 0, 266, 30, C.ink, "middle", 800)}
      <g transform="translate(175 -300) rotate(9)">${card(-120, -34, 240, 70, C.cream, 8, 5)}${sans("ISO 26262", 0, 13, 32, C.ink, "middle", 800)}</g></g>
    <g class="pn" data-x="1560">${card(-280, -330, 560, 640, C.mint, 14, 7)}
      <g transform="translate(-60 -10) scale(.95)">${win("student.c", C.cream, 260, 190)}<path d="M-90 -135 L0 -175 L90 -135 L0 -95Z" fill="${C.ink}"/><path d="M60 -128 v50" stroke="${C.yellow}" stroke-width="6"/></g>
      <g class="sg" transform="translate(150 -120) scale(.5)">${ghost()}</g>
      ${card(-250, 220, 500, 70, C.cream, 8, 5)}${sans("learn QNX with no board", 0, 266, 30, C.ink, "middle", 800)}</g>`,
  draw(t, g, w) {
    const at = [w("teams") - .3, w("rehearse") - .3, w("students") - .3];
    $$(".pn", g).forEach((p, i) => { const k = pop(t, at[i], .5); T(p, +p.dataset.x, 500 + (1 - k) * 1300 + wob(t, .25, 4, i), 1, [-2, 1.5, -1][i] * k); });
    $$(".ck .tk", g).forEach((c, i) => drawTick(c, prog(t, w("failures") + i * .22, w("failures") + i * .22 + .2)));
    T($(".sg", g), 150 + wob(t, .5, 10), -120 + wob(t, .7, 12), .5);
  },
  sfx: w => [[w("teams") - .3, "whoosh", .6], [w("rehearse") - .3, "whoosh", .6], ...[...Array(5)].map((_, i) => [w("failures") + i * .22, "tick", .35]), [w("students") - .3, "whoosh", .6]],
},

/* ------------------------------------------------------------ 17. end */
{
  name: "end", lead: .45, tail: 3.0, min: 8.5,
  svg: w => `<g class="rays">${burst(0, 0, 18, C.teal, "#33ab9c", 1500)}</g><rect x="-40" y="-40" width="2000" height="1160" fill="url(#wall)" opacity=".5"/>
    <g class="gh">${ghost()}</g>
    <g class="ttl">${poster("GhostBoard", 960, 640, 180)}</g>
    <g class="l1" opacity="0">${serif("Test before the hardware exists.", 960, 735, 54, C.cream, "middle", 600)}</g>
    <g class="l2" opacity="0">${serif("Then break it, on purpose.", 960, 808, 54, C.yellow, "middle", 600)}</g>
    <g class="url" opacity="0">${card(530, 860, 860, 84, C.cream, 10, 5)}${mono("github.com/Mohit242-bit/ghostboard", 960, 915, 36, C.ink, "middle", 700)}</g>
    <g class="foot" opacity="0">${sans("QNX 8.0 · Apache-2.0 · no board needed", 960, 1000, 28, C.cream, "middle", 600)}</g>`,
  draw(t, g, w) {
    $(".rays", g).setAttribute("transform", `translate(960 330) rotate(${t * 5})`);
    const k = pop(t, .05, .6);
    T($(".gh", g), 960, lerp(700, 290, k) + wob(t, .6, 10), lerp(.4, 1.0, k), wob(t, .4, 4));
    const wink = t > w("purpose") && t < w("purpose") + .5;
    $$(".gh .eye", g).forEach((e, i) => e.style.transform = `scaleY(${i === 1 && wink ? .1 : ((t + 1) % 2.8 < .12 ? .1 : 1)})`);
    const kt = pop(t, .25, .5);
    T($(".ttl", g), 960 * (1 - kt), 640 * (1 - kt), kt);
    O($(".l1", g), prog(t, w("Test") - .1, w("Test") + .15));
    O($(".l2", g), prog(t, w("Then") - .1, w("Then") + .15));
    O($(".url", g), prog(t, w("purpose") + .3, w("purpose") + .6));
    O($(".foot", g), prog(t, w("purpose") + .6, w("purpose") + .9));
  },
  sfx: w => [[.05, "whoosh", .7], [.25, "pop"], [w("purpose"), "ding", .6]],
},
];
