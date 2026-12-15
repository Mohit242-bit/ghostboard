#!/usr/bin/env node
// Screenshot the part of a public web page that contains some text, for the
// demo video's evidence scene (GitHub pull requests and their replies).
//
//   node --experimental-websocket tools/video/snap.mjs <out.png> <url> <text> [css selector] [extra rows, in px]
//
// <text> may hold several pieces separated by "&&"; the block must contain all.
// The page is opened in headless Chrome at 1280 px wide, the smallest element
// matching the selector (default: any element) whose text contains <text> is
// scrolled into view, and that element's box, with a margin, is saved at 2x.
//
// SPDX-FileCopyrightText: 2026 Mohit Rawat
// SPDX-License-Identifier: Apache-2.0
import { spawn } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [out, url, text, selector = "*", padArg = "0"] = process.argv.slice(2);
const pad = Number(padArg);       // extra height above and below, e.g. lines of a diff around the match
if (!out || !url || !text) { console.error("usage: snap.mjs <out.png> <url> <text> [selector]"); process.exit(2); }
const port = 9800 + Math.floor(Math.random() * 150);
const profile = mkdtempSync(join(tmpdir(), "gb-snap-"));
const chrome = spawn(process.env.CHROME || "google-chrome", ["--headless=new", `--remote-debugging-port=${port}`,
  `--user-data-dir=${profile}`, "--hide-scrollbars", "--no-first-run", "--force-color-profile=srgb", "about:blank"], { stdio: "ignore" });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let ws, id = 0;
const pending = new Map();
const send = (method, params = {}) => new Promise((resolve, reject) => {
  const n = ++id; pending.set(n, { resolve, reject }); ws.send(JSON.stringify({ id: n, method, params }));
});
async function main() {
  let target;
  for (let i = 0; i < 100 && !target; i++) {
    try { target = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find(t => t.type === "page"); } catch { /* starting */ }
    if (!target) await sleep(100);
  }
  ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise(r => { ws.onopen = r; });
  ws.onmessage = ev => { const m = JSON.parse(ev.data); const p = pending.get(m.id); if (p) { pending.delete(m.id); m.error ? p.reject(new Error(m.error.message)) : p.resolve(m.result); } };
  await send("Emulation.setDeviceMetricsOverride", { width: 1280, height: 900, deviceScaleFactor: 2, mobile: false });
  await send("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: "dark" }] });
  await send("Page.navigate", { url });
  const find = `(() => {
    const want = ${JSON.stringify(text)}.split("&&");
    const els = [...document.querySelectorAll(${JSON.stringify(selector)})].filter(e => e.innerText && want.every(w => e.innerText.includes(w)));
    // the smallest matching block
    els.sort((a, b) => a.innerText.length - b.innerText.length);
    const e = els[0]; if (!e) return null;
    e.scrollIntoView({ block: "center" });
    const r = e.getBoundingClientRect();
    return { x: r.left + scrollX, y: r.top + scrollY, w: r.width, h: r.height };   // page coordinates
  })()`;
  let box = null;
  for (let i = 0; i < 60 && !box; i++) {
    await sleep(500);
    box = (await send("Runtime.evaluate", { expression: find, returnByValue: true })).result.value;
  }
  if (!box) throw new Error(`no element containing "${text}"`);
  await sleep(800);
  box = (await send("Runtime.evaluate", { expression: find, returnByValue: true })).result.value;
  const m = 16;
  const clip = { x: Math.max(0, box.x - m), y: Math.max(0, box.y - m - pad), width: Math.min(1280, box.w + 2 * m), height: box.h + 2 * m + 2 * pad, scale: 1 };
  const shot = await send("Page.captureScreenshot", { format: "png", clip, captureBeyondViewport: true });
  writeFileSync(out, Buffer.from(shot.data, "base64"));
  console.log(`${out}: ${Math.round(clip.width)}x${Math.round(clip.height)} css px`);
}
main().then(() => 0, e => { console.error("snap:", e.message); return 1; }).then(code => {
  try { ws?.close(); } catch { /* closed */ }
  chrome.kill("SIGKILL");
  setTimeout(() => { rmSync(profile, { recursive: true, force: true }); process.exit(code); }, 300);
});
