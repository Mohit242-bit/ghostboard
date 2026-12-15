// The film's clock: lays the scenes of scenes.js end to end, timed by the
// narration, and draws any moment of the film on request (gbRender.at(t)).
// SPDX-FileCopyrightText: 2026 Mohit Rawat
// SPDX-License-Identifier: Apache-2.0
"use strict";
const Q = new URLSearchParams(location.search);
const TR = 0.5;                       // scenes overlap by this much: the wipe
const film = $("#film");
let TOTAL = 0;
const CAPS = [];

function fit() { film.style.transform = `scale(${innerWidth / 1920})`; }
addEventListener("resize", fit); fit();

// Paper grain: noise and a few fibres, drawn once.
(function grain() {
  const c = $("#grain"), g = c.getContext("2d"), im = g.createImageData(c.width, c.height);
  let s = 12345; const rnd = () => (s = (s * 16807) % 2147483647) / 2147483647;
  for (let i = 0; i < im.data.length; i += 4) {
    const v = 255 - Math.pow(rnd(), 3) * 70;
    im.data[i] = v; im.data[i + 1] = v * .985; im.data[i + 2] = v * .95; im.data[i + 3] = 255;
  }
  g.putImageData(im, 0, 0);
  g.globalAlpha = .06; g.strokeStyle = "#5a4a2a"; g.lineWidth = .7;
  for (let i = 0; i < 260; i++) { const x = rnd() * 960, y = rnd() * 540, a = rnd() * 6.3, l = 6 + rnd() * 18;
    g.beginPath(); g.moveTo(x, y); g.quadraticCurveTo(x + Math.cos(a) * l, y + Math.sin(a + 1) * l, x + Math.cos(a) * l * 2, y + Math.sin(a) * l * 2); g.stroke(); }
  const v = g.createRadialGradient(480, 270, 200, 480, 270, 620); v.addColorStop(0, "rgba(0,0,0,0)"); v.addColorStop(1, "rgba(60,40,10,.25)");
  g.globalAlpha = 1; g.fillStyle = v; g.fillRect(0, 0, 960, 540);
  c.style.width = "1920px"; c.style.height = "1080px";
})();

// The word helper a scene gets: w("ninety") is when that word starts, in the
// scene's own time; w("motor", 2) the second "motor"; w(5) the sixth word.
function wordClock(sc) {
  const norm = s => s.toLowerCase().replace(/[^a-z0-9']/g, "");
  const find = (q, n = 1) => {
    if (typeof q === "number") return sc.words[Math.min(q, sc.words.length - 1)];
    let k = 0;
    for (const x of sc.words) if (norm(x.w).startsWith(norm(q)) && ++k === n) return x;
    console.warn(`${sc.name}: no word "${q}"`); return sc.words[0] || { t0: 0, t1: 0 };
  };
  const w = (q, n) => sc.lead + find(q, n).t0;
  w.end = (q, n) => sc.lead + find(q, n).t1;
  w.voice = () => sc.lead;                       // when the line starts
  w.done = () => sc.lead + sc.vdur;              // when it ends
  w.dur = () => sc.dur;
  return w;
}

function buildCaptions(sc) {
  const ws = sc.words;
  let chunk = [];
  const flush = () => { if (chunk.length) CAPS.push({ sc, words: chunk }); chunk = []; };
  ws.forEach((x, i) => {
    chunk.push(x);
    const end = /[.?!]$/.test(x.w), soft = /[,:;]$/.test(x.w);
    if (end || (soft && chunk.length >= 4) || chunk.length >= 8) flush();
  });
  flush();
}

async function setup() {
  const v = await (await fetch("/build/video/toon/voice/voice.json")).json();
  let t = 0;
  for (const sc of SCENES) {
    const line = v.lines[sc.name];
    sc.vdur = line ? line.dur : 0;
    sc.words = line ? line.words : [];
    sc.lead = sc.lead ?? .55;
    sc.tail = sc.tail ?? .75;
    sc.dur = Math.max(sc.min || 0, sc.lead + sc.vdur + sc.tail);
    sc.start = t;
    t += sc.dur - TR;
    sc.w = wordClock(sc);
    if (sc.screen && typeof sc.screen.keys === "function") sc.screen.keys = sc.screen.keys(sc.w);
    buildCaptions(sc);
    // The scene's layers: its drawing, and a layer for a screen.
    const div = document.createElement("div");
    div.className = "scene";
    div.innerHTML = `<div class="html"></div><svg viewBox="0 0 1920 1080"><g class="art" filter="url(#${sc.boil || "boil"})">${sc.svg(sc.w)}</g></svg>`;
    if (sc.under) div.insertAdjacentHTML("afterbegin", `<svg viewBox="0 0 1920 1080"><g filter="url(#boil)">${sc.under(sc.w)}</g></svg>`);
    $("#scenes").append(div);
    sc.el = div;
    sc.g = $("svg:last-of-type", div);
    if (sc.screen) await makeScreen(sc);
  }
  TOTAL = t + TR;
  if (Q.has("noboil")) $$("[filter]").forEach(e => e.removeAttribute("filter"));
  // Captions, in absolute time.
  CAPS.forEach((c, i) => {
    const sc = c.sc, base = sc.start + sc.lead;
    c.t0 = base + c.words[0].t0 - .12;
    const next = CAPS[i + 1];
    c.t1 = next && next.sc === sc ? base + next.words[0].t0 - .12 : Math.min(base + c.words[c.words.length - 1].t1 + .55, sc.start + sc.dur - TR * .5);
    c.html = c.words.map(x => `<span>${x.w.replace(/&/g, "&amp;").replace(/</g, "&lt;")}</span>`).join(" ");
  });
  await document.fonts.ready;
  return TOTAL;
}

// A real session (or the phone clip) on a screen in the scene.
async function makeScreen(sc) {
  const s = sc.screen, box = document.createElement("div");
  box.className = "glass";
  Object.assign(box.style, { left: s.x + "px", top: s.y + "px", width: s.w + "px", height: s.h + "px" });
  $(".html", sc.el).append(box);
  if (s.frames) {                      // a folder of JPEG frames: build/video/toon/<name>/0001.jpg ...
    const img = document.createElement("img");
    box.append(img);
    s.img = img;
    return;
  }
  const f = document.createElement("iframe");
  f.width = s.vw; f.height = s.vh;
  f.style.transform = `scale(${s.w / s.vw})`;
  f.src = s.src;
  box.append(f);
  await new Promise(r => f.onload = r);
  for (let i = 0; !f.contentWindow.gbRender; i++) { if (i > 200) throw new Error("no gbRender in " + s.src); await new Promise(r => setTimeout(r, 50)); }
  await f.contentWindow.gbRender.ready;
  s.win = f.contentWindow;
}

// keys: w => [[scene time, session time], ...] to follow the narration beat
// by beat, with w() giving when a word is said; otherwise the session runs
// from "from" at "speed", after "delay".
function keyed(keys, lt) {
  if (lt <= keys[0][0]) return keys[0][1];
  for (let i = 1; i < keys.length; i++)
    if (lt <= keys[i][0]) return lerp(keys[i - 1][1], keys[i][1], (lt - keys[i - 1][0]) / (keys[i][0] - keys[i - 1][0]));
  return keys[keys.length - 1][1];
}

async function screenAt(sc, lt) {
  const s = sc.screen, at = s.keys ? keyed(s.keys, lt) : Math.max(0, (s.from || 0) + Math.max(0, lt - (s.delay || 0)) * (s.speed || 1));
  if (s.frames) {
    const n = clamp(Math.floor(at * 30) + 1, 1, s.count);
    const src = `/build/video/toon/${s.frames}/${String(n).padStart(4, "0")}.jpg`;
    if (s.img.dataset.src !== src) { s.img.dataset.src = src; s.img.src = src; await s.img.decode().catch(() => {}); }
    return;
  }
  await s.win.gbRender.at(at);
}

let lastSeed = -1;
async function at(t) {
  const seed = Math.floor(t * 12) % 9 + 1;
  if (seed !== lastSeed && !Q.has("still")) { $$("feImage.nimg").forEach(f => f.setAttribute("href", `noise/n${seed}.png`)); lastSeed = seed;
    $("#grain").style.transform = `translate(${(seed * 37) % 7 - 3}px, ${(seed * 53) % 7 - 3}px)`; }
  let main = null;
  for (const sc of SCENES) {
    const lt = t - sc.start, on = lt >= 0 && lt < sc.dur;
    sc.el.classList.toggle("on", on);
    if (!on) continue;
    main = sc;
    sc.draw && sc.draw(lt, sc.g, sc.w);
    if (sc.screen) await screenAt(sc, lt);
    // The later of two overlapping scenes wipes in over the earlier one.
    const p = E.io(prog(lt, 0, TR));
    if (sc.start > 0 && p < 1 && !sc.cut) {
      const X = lerp(1920 + 260, -260, p), xt = X + 200, xb = X - 200;
      sc.el.style.clipPath = `polygon(${xt}px 0,2400px 0,2400px 1080px,${xb}px 1080px)`;
      $("#wipeline").setAttribute("d", `M${xt} -20 L${xb} 1100`);
    } else sc.el.style.clipPath = "";
  }
  const wiping = SCENES.some(sc => { const lt = t - sc.start; return sc.start > 0 && !sc.cut && lt >= 0 && lt < TR; });
  if (!wiping) $("#wipeline").setAttribute("d", "");
  // Captions.
  const cap = $("#cap"), c = CAPS.find(x => t >= x.t0 && t < x.t1);
  if (!c) cap.style.opacity = 0;
  else {
    if (cap.dataset.k !== String(CAPS.indexOf(c))) { cap.dataset.k = CAPS.indexOf(c); cap.innerHTML = c.html; }
    const k = tw(t, c.t0, c.t0 + .16), base = c.sc.start + c.sc.lead;
    cap.style.opacity = k; cap.style.transform = `translateY(${(1 - k) * 14}px)`;
    $$("span", cap).forEach((sp, i) => {
      const x = c.words[i], nx = c.words[i + 1], a = base + x.t0, b = nx ? base + nx.t0 : base + x.t1 + .2;
      sp.classList.toggle("said", t >= a);
      sp.style.backgroundSize = t >= a && t < b ? `${(prog(t, a, Math.min(b, a + .25)) * 100).toFixed(0)}% 42%` : "0 42%";
    });
  }
  // The corner tag.
  const tag = $("#tag");
  if (main && main.tag) {
    const real = typeof main.tag === "object";
    const html = real ? `<b></b>${main.tag.text}` : main.tag;
    if (tag.dataset.html !== html) { tag.dataset.html = html; tag.innerHTML = html; tag.className = real ? "real" : ""; }
    const lt = t - main.start;
    tag.style.opacity = tw(lt, TR * .6, TR * .6 + .25) * (1 - tw(lt, main.dur - TR * .9, main.dur - TR * .5));
    if (real) $("b", tag).style.opacity = Math.floor(t * 1.6) % 2 ? .25 : 1;
  } else tag.style.opacity = 0;
  return true;
}

// What tools/video/toon/build.sh needs to place the voice and the sounds.
function timeline() {
  return {
    total: TOTAL,
    scenes: SCENES.map(sc => ({ name: sc.name, start: +sc.start.toFixed(3), dur: +sc.dur.toFixed(3), voice: +(sc.start + sc.lead).toFixed(3),
      sfx: (sc.sfx ? sc.sfx(sc.w) : []).map(([lt, name, gain = 1]) => [+(sc.start + lt).toFixed(3), name, gain]) })),
  };
}

window.gbRender = { ready: setup(), at, timeline: () => timeline() };
// Viewing in a browser: ?t=<seconds> shows one moment; ?scene=<name>&t= one moment of a scene; ?play plays it.
window.gbRender.ready.then(async () => {
  if (Q.has("render")) return;
  let t = +(Q.get("t") || 0);
  if (Q.get("scene")) t += SCENES.find(s => s.name === Q.get("scene")).start;
  if (Q.has("play")) { const t0 = performance.now() - t * 1000; const loop = async () => { await at((performance.now() - t0) / 1000 % TOTAL); requestAnimationFrame(loop); }; loop(); }
  else at(t);
});
