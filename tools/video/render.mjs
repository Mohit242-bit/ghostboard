#!/usr/bin/env node
// Render one segment of the demo video, frame by frame, with headless Chrome.
//
//   node --experimental-websocket tools/video/render.mjs <out.mp4> <url> <seconds> [start] [fps] [speed]
//   (with <out> ending in .json: write the page's gbRender.timeline() instead)
//
// The page must define window.gbRender = { ready: Promise, at(t) }: the bench's
// replay page in render mode (?replay=<scene>&render) or tools/video/cards.html.
// For each frame the script calls at(t), takes a screenshot and pipes it to
// ffmpeg, so the video shows the recording at exactly t, however fast this
// machine is. <seconds> is the length of the output; with a speed above 1 the
// page's time runs that much faster (frame i shows start + i / fps * speed).
// Output: 1920x1080, H.264, no audio.
//
// SPDX-FileCopyrightText: 2026 Mohit Rawat
// SPDX-License-Identifier: Apache-2.0
import { spawn } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [out, url, secondsArg, startArg = "0", fpsArg = "30", speedArg = "1"] = process.argv.slice(2);
if (!out || !url || !secondsArg) {
  console.error("usage: render.mjs <out.mp4> <url> <seconds> [start] [fps] [speed]");
  process.exit(2);
}
const seconds = Number(secondsArg), start = Number(startArg), fps = Number(fpsArg), speed = Number(speedArg);
const W = 1440, H = 810, SCALE = 4 / 3;           // laid out at 1440x810, captured at 1920x1080
const port = 9300 + Math.floor(Math.random() * 500);
const profile = mkdtempSync(join(tmpdir(), "gb-render-"));
const chrome = spawn(process.env.CHROME || "google-chrome", [
  "--headless=new", `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, "--hide-scrollbars",
  "--mute-audio", "--no-first-run", "--no-default-browser-check", "--force-color-profile=srgb",
  ...(process.env.CHROME_FLAGS ? process.env.CHROME_FLAGS.split(" ") : []), "about:blank",
], { stdio: "ignore" });

const sleep = ms => new Promise(r => setTimeout(r, ms));
async function target() {
  for (let i = 0; i < 100; i++) {
    try {
      const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
      const page = list.find(t => t.type === "page");
      if (page) return page.webSocketDebuggerUrl;
    } catch { /* Chrome is still starting */ }
    await sleep(100);
  }
  throw new Error("Chrome did not start");
}

let ws, nextId = 0;
const pending = new Map(), waiters = [];
function send(method, params = {}) {
  const id = ++nextId;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((resolve, reject) => pending.set(id, { resolve, reject, method }));
}
function once(method) { return new Promise(resolve => waiters.push({ method, resolve })); }
async function evaluate(expression) {
  const r = await send("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error(`${expression}: ${r.exceptionDetails.exception?.description || r.exceptionDetails.text}`);
  return r.result.value;
}

async function main() {
  ws = new WebSocket(await target());
  await new Promise((resolve, reject) => { ws.onopen = resolve; ws.onerror = reject; });
  ws.onmessage = ev => {
    const m = JSON.parse(ev.data);
    if (m.id && pending.has(m.id)) {
      const p = pending.get(m.id);
      pending.delete(m.id);
      if (m.error) p.reject(new Error(`${p.method}: ${m.error.message}`));
      else p.resolve(m.result);
    } else if (m.method) {
      for (let i = waiters.length - 1; i >= 0; i--)
        if (waiters[i].method === m.method) { waiters[i].resolve(m.params); waiters.splice(i, 1); }
    }
  };
  await send("Page.enable");
  await send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: SCALE, mobile: false });
  await send("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: "dark" }] });
  const loaded = once("Page.loadEventFired");
  await send("Page.navigate", { url });
  await loaded;
  for (let i = 0; !(await evaluate("typeof window.gbRender === 'object'")); i++) {
    if (i > 100) throw new Error("the page has no gbRender");
    await sleep(50);
  }
  await evaluate("window.gbRender.ready");
  await evaluate("document.fonts.ready.then(() => true)");

  if (out.endsWith(".json")) {          // the page's timeline (tools/video/toon), not frames
    const { writeFileSync } = await import("node:fs");
    writeFileSync(out, JSON.stringify(await evaluate("window.gbRender.timeline()"), null, 1));
    console.log(`${out}: timeline`);
    return;
  }
  const ff = spawn("ffmpeg", ["-hide_banner", "-loglevel", "error", "-y", "-f", "image2pipe", "-c:v", "mjpeg",
    "-framerate", String(fps), "-i", "-", "-c:v", "libx264", "-preset", "medium", "-crf", "16",
    "-pix_fmt", "yuv420p", "-r", String(fps), "-movflags", "+faststart", out], { stdio: ["pipe", "inherit", "inherit"] });
  const done = new Promise((resolve, reject) => ff.on("exit", c => c === 0 ? resolve() : reject(new Error(`ffmpeg exited with ${c}`))));
  const frames = Math.round(seconds * fps);
  for (let i = 0; i < frames; i++) {
    await evaluate(`window.gbRender.at(${(start + i / fps * speed).toFixed(4)})`);
    const shot = await send("Page.captureScreenshot", { format: "jpeg", quality: 94, fromSurface: true });
    if (!ff.stdin.write(Buffer.from(shot.data, "base64"))) await new Promise(r => ff.stdin.once("drain", r));
  }
  ff.stdin.end();
  await done;
  console.log(`${out}: ${frames} frames, ${seconds}s from ${start}s at ${speed}x`);
}

main().then(() => 0, e => { console.error("render:", e.message); return 1; }).then(code => {
  try { ws?.close(); } catch { /* already closed */ }
  chrome.kill("SIGKILL");
  setTimeout(() => { rmSync(profile, { recursive: true, force: true }); process.exit(code); }, 300);
});
