/* lab.js - the film maker's page.
 *
 *     recipe.js    a film as an object and as text
 *     can.js       its cartridge
 *     controls.js  knobs, curves, wheel, pads
 *     filmback.wasm  the camera's own engine and shelf; see web/lab.c
 *
 * GPL-2.0-or-later. Part of Filmback. */
import { blank, read, write, fileName, toLink, fromLink, KINDS, HUES } from "./recipe.js";
import { labelOf, drawCan } from "./can.js";
import { el, sheet, drag, clamp, knob, curves, wheel, tint, pad } from "./controls.js";

const $ = (id) => document.getElementById(id);
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
const hex = (c) => "#" + c.map((v) => Math.round(v).toString(16).padStart(2, "0")).join("");
const unhex = (s) => [1, 3, 5].map((i) => parseInt(s.slice(i, i + 2), 16));

let film = blank();                     // the one on the bench
let shelf = [];                         // { file, text, film, label }
let from = "";                          // the file it began as
const past = [], future = [];

/* ------------------------------------------------------------- the engine */

const { instance: { exports: core } } = await WebAssembly.instantiate(await (await fetch("filmback.wasm")).arrayBuffer(), {});
const enc = new TextEncoder(), dec = new TextDecoder();
const memory = () => new Uint8Array(core.memory.buffer);
const put = (bytes) => { const at = core.lab_room(bytes.length + 1); memory().set(bytes, at); memory()[at + bytes.length] = 0; return at; };
const cstr = (at) => { const m = memory(); let e = at; while (m[e]) e++; return dec.decode(m.subarray(at, e)); };

/* Places in the engine's memory that stay: the films' text, the film being
 * made, the camera's screen. Behind them, whatever the photo needs. */
let textAt, lcdAt, inAt, outAt, W = 0, H = 0;

async function boot() {
  const names = (await (await fetch("films/list.txt")).text()).split(/\s+/).filter(Boolean);
  const texts = await Promise.all(names.map(async (n) => (await fetch("films/" + n)).text()));
  shelf = names.map((file, i) => ({ file, text: texts[i], film: read(texts[i]) }));
  textAt = core.lab_room(8192); lcdAt = core.lab_room(720 * 240 * 4);
  for (const s of shelf) { s.bytes = enc.encode(s.text); s.at = put(s.bytes); s.nameAt = put(enc.encode(s.file)); }
  mineName = put(enc.encode("YOURFILM.FLM"));
  core.lab_keep();
}
let mineName;

function tell() {                       // the film, to the engine
  const b = enc.encode(write(film));
  memory().set(b, textAt); memory()[textAt + b.length] = 0;
  const bad = core.lab_film(textAt, b.length);
  if (bad) console.warn("the recipe has a mistake in line", bad);
  return b.length;
}

/* -------------------------------------------------------------- the photo */

const after = $("after"), ghost = el("canvas"), before = $("before"), loupe = $("loupe"), print = $("print");
ghost.style.cssText = "opacity: 0; pointer-events: none"; after.after(ghost);
let base = null, big = 3, rawBytes = null, photoName = "", large = null;

/* A plain print of the photo, at the size it is shown in. big: how many dots of
 * the finished print, 4368 x 2912 at most, go into one of these. */
function lay(bitmap) {
  const most = 1400, side = Math.max(bitmap.width, bitmap.height), k = Math.min(1, most / side);
  W = Math.max(200, Math.round(bitmap.width * k)); H = Math.max(134, Math.round(bitmap.height * k));
  for (const c of [after, ghost, before]) { c.width = W; c.height = H; }
  const g = before.getContext("2d"); g.imageSmoothingQuality = "high"; g.drawImage(bitmap, 0, 0, W, H);
  base = g.getImageData(0, 0, W, H);
  big = Math.min(4368 / Math.max(W, H), 2912 / Math.min(W, H));
  /* for the loupe: the photo as large as it is */
  large = document.createElement("canvas"); const q = Math.min(1, (big * Math.max(W, H)) / side);
  large.width = Math.round(bitmap.width * q); large.height = Math.round(bitmap.height * q);
  large.getContext("2d").drawImage(bitmap, 0, 0, large.width, large.height);
  print.style.aspectRatio = `${W} / ${H}`; $("frame").classList.toggle("tall", H > W);
  room();
}

let loupeAt = 0;
const LOUPE = 640;
function room() { core.lab_clear(); inAt = core.lab_room(W * H * 4); outAt = core.lab_room(W * H * 4); loupeAt = core.lab_room(LOUPE * LOUPE * 4); memory().set(base.data, inAt); }

/* The film, on a plain print or a part of it: glow first, since that is light;
 * then the film's colors; and its grain on top. which: whose lights. */
const SEED = 7;
function expose(at, w, h, x0, y0, dots, which) {
  core.lab_glow(at, w, h, x0, y0, dots, which);
  core.lab_colors(at, at, w * h);
  core.lab_grain(at, w, h, Math.round(x0), Math.round(y0), dots, SEED);
  return new ImageData(new Uint8ClampedArray(core.memory.buffer, at, w * h * 4).slice(), w, h);
}

let histogram = null;
function render() {
  if (!base) return;
  tell();
  core.lab_light(inAt, W, H, big, 0);
  memory().copyWithin(outAt, inAt, inAt + W * H * 4);
  const im = expose(outAt, W, H, 0, 0, big, 0);
  after.getContext("2d").putImageData(im, 0, 0);
  const h = new Float32Array(64); let top = 1;
  for (let i = 0; i < im.data.length; i += 4 * 13) h[(im.data[i] * 77 + im.data[i + 1] * 150 + im.data[i + 2] * 29) >> 10]++;
  for (let i = 1; i < 63; i++) top = Math.max(top, h[i]);
  histogram = Array.from(h, (v) => Math.min(1, v / top));
}

let queued = 0;
function soon() { if (!queued) queued = requestAnimationFrame(() => { queued = 0; render(); widgets.forEach((w) => w.live && w.draw()); }); }

/* From one film to another: the old finished print fades into the new finished
 * print, and nothing else is ever on the screen. Who clicks on in the middle of
 * it goes on from what is there. */
let fading = null;
function swap() {
  if (calm || !base) { changedAll(true); return; }
  const left = fading ? +getComputedStyle(ghost).opacity : 0, now = document.createElement("canvas"), g = now.getContext("2d");
  now.width = W; now.height = H; g.drawImage(after, 0, 0);
  if (left) { g.globalAlpha = left; g.drawImage(ghost, 0, 0); }
  still();
  ghost.getContext("2d").drawImage(now, 0, 0);
  changedAll(true);
  const f = fading = ghost.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 200 });
  f.onfinish = () => { if (fading === f) fading = null; };
}
function still() { if (fading) fading.cancel(); fading = null; }

function say(t) { $("say").textContent = t; }
function toast(t) { const b = $("toast"); b.textContent = t; b.classList.add("on"); clearTimeout(toast.t); toast.t = setTimeout(() => b.classList.remove("on"), 3200); }

async function usePhoto(blob, name) {
  photoName = name; rawBytes = null; $("full").hidden = true;
  try {
    if (/\.cr2$/i.test(name)) {
      say("Developing your raw...");
      await wait(30);
      const raw = new Uint8Array(await blob.arrayBuffer()), plain = shelf.find((s) => s.file === "PLAIN.FLM");
      const jpeg = develop(raw, plain ? plain.text : "NAME Plain\n", 95);
      lay(await createImageBitmap(new Blob([jpeg], { type: "image/jpeg" })));
      rawBytes = raw; $("full").hidden = false;
      say("A raw from a 5D. The big button makes the camera's own print of it, dot for dot.");
    } else {
      lay(await createImageBitmap(blob));
      say(name ? "A finished picture. A .CR2 from a 5D shows exactly what the camera will make." : "");
    }
    still(); split(0); render(); paintAll();
  } catch (e) {
    say(typeof e === "string" ? e : "That file can't be read as a picture."); if (typeof e !== "string") console.error(e);
    if (base) { room(); render(); }
  }
}

/* The whole job, as the camera does it. */
function develop(raw, text, quality = 92) {
  core.lab_clear();
  const t = enc.encode(text), n = 11e6, tAt = put(t), rAt = put(raw), pAt = core.lab_room(n);
  core.lab_film(tAt, t.length);
  const size = core.lab_develop(rAt, raw.length, pAt, n, quality, 1);
  const out = size > 0 ? memory().slice(pAt, pAt + size) : null;
  if (base) room(); else core.lab_clear();
  if (!out) throw `It can't be developed: ${cstr(core.lab_error(-size))}. Raws from a Canon EOS 5D (the first one) work.`;
  return out;
}

$("full").onclick = async () => {
  say("Printing 12.7 megapixels..."); await wait(30);
  const t = performance.now(), jpeg = develop(rawBytes, write(film)), s = ((performance.now() - t) / 1000).toFixed(1);
  save(new Blob([jpeg], { type: "image/jpeg" }), photoName.replace(/\.cr2$/i, "") + " " + (film.name.replace(/[^\w -]/g, "") || "film") + ".jpg");
  render(); say(`Printed in ${s} s. The 5D needs about 19.`);
};

function save(blob, name) { const a = el("a"); a.href = URL.createObjectURL(blob); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 9000); }

/* before and after */
let cut = 0;
function split(v) { cut = clamp(v, 0, 1); before.style.clipPath = `inset(0 ${100 - cut * 100}% 0 0)`; $("split").style.left = cut * 100 + "%"; $("split").setAttribute("aria-valuenow", Math.round(cut * 100)); }
drag($("split"), (x, y, first, e) => { const r = print.getBoundingClientRect(); split((e.clientX - r.left) / r.width); });
$("split").addEventListener("keydown", (e) => { const k = { ArrowLeft: -0.05, ArrowRight: 0.05 }[e.key]; if (k) { e.preventDefault(); split(cut + k); } });

/* The loupe: one dot of the finished print, one dot of the screen. Grain and
 * glow belong to the print and stay where they are when the loupe moves. */
function look(x, y) {
  const S = loupe.clientWidth || 220, r = print.getBoundingClientRect(), n = Math.min(LOUPE, Math.round(S * Math.min(window.devicePixelRatio || 1, 2)));
  if (loupe.width !== n) loupe.width = loupe.height = n;
  const at = (v, all, dots) => Math.round(clamp((v / all) * dots - n / 2, 0, dots - n));
  const x0 = at(x, r.width, W * big), y0 = at(y, r.height, H * big), q = large.width / (W * big);
  const g = loupe.getContext("2d", { willReadFrequently: true }); g.imageSmoothingQuality = "high";
  g.drawImage(large, x0 * q, y0 * q, n * q, n * q, 0, 0, n, n);
  memory().set(g.getImageData(0, 0, n, n).data, loupeAt);
  g.putImageData(expose(loupeAt, n, n, x0, y0, 1, 0), 0, 0);
  loupe.style.transform = `translate(${x - S / 2}px, ${y - S / 2}px)`;
}
let looking = 0;
print.addEventListener("pointerdown", (e) => { if (e.target.closest(".split") || !base) return; const r = print.getBoundingClientRect(); looking = 1; loupe.classList.add("on"); print.setPointerCapture(e.pointerId); look(e.clientX - r.left, e.clientY - r.top); });
print.addEventListener("pointermove", (e) => { if (!looking) return; const r = print.getBoundingClientRect(); look(clamp(e.clientX - r.left, 0, r.width), clamp(e.clientY - r.top, 0, r.height)); });
for (const n of ["pointerup", "pointercancel"]) print.addEventListener(n, () => { looking = 0; loupe.classList.remove("on"); });

/* ------------------------------------------------------------ the cartridge */

let label = null, turn = 0, spin = 0, out = 0, wantOut = 0.55, held = false, awake = false;
const [canvas, paintCan] = (() => {
  const c = $("can");
  const paint = () => {
    const w = c.clientWidth, h = c.clientHeight, k = Math.min(window.devicePixelRatio || 1, 2); if (!w || !label) return;
    if (c.width !== Math.round(w * k)) { c.width = Math.round(w * k); c.height = Math.round(h * k); }
    const g = c.getContext("2d"); g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, w, h);
    const s = g.createRadialGradient(w * 0.42, h - 10, 4, w * 0.42, h - 10, w * 0.42); s.addColorStop(0, "rgba(0,0,0,.7)"); s.addColorStop(1, "rgba(0,0,0,0)");
    g.save(); g.scale(1, 0.18); g.translate(0, (h - 12) / 0.18 - (h - 10)); g.fillStyle = s; g.fillRect(0, h - 200, w, 400); g.restore();
    const ch = Math.min(h - 26, w * 1.12); drawCan(g, w * 0.42 - ch * 0.25, h - ch - 14, ch, label, turn, out);
  };
  new ResizeObserver(paint).observe(c);
  return [c, paint];
})();
function roll() { if (!awake) { awake = true; requestAnimationFrame(step); } }
function step() {
  if (!held) { turn += spin; spin *= 0.94; if (Math.abs(spin) < 0.004) { const near = Math.round(turn); spin = 0; turn += (near - turn) * 0.12; if (Math.abs(near - turn) < 0.0008) turn = near; } }
  out += (wantOut - out) * 0.12;
  paintCan();
  if (held || spin || turn !== Math.round(turn) || Math.abs(wantOut - out) > 0.002) requestAnimationFrame(step); else awake = false;
}
{ let x0, t0; drag(canvas, (x, y, first) => { if (first) { held = true; x0 = x; t0 = turn; spin = 0; } else { const t = t0 + (x - x0) / 260; spin = (t - turn) * 0.7; turn = t; } roll(); }, () => { held = false; roll(); }); }
function newLabel(jump) { label = labelOf(film); document.documentElement.style.setProperty("--a", hex(readable(film.accent))); if (jump && !calm) { spin = 0.115; out = 0; } else if (jump) out = wantOut; roll(); if (jump) paintCan(); else paintCan(); }
/* on black, a dark color needs some help */
function readable(c) { const l = (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000, t = l < 95 ? (95 - l) / (255 - l) : 0; return c.map((v) => v + (255 - v) * t); }

/* ------------------------------------------------------------- the shelf */

function makeShelf() {
  const box = $("shelf");
  shelf.forEach((s, i) => {
    s.label = labelOf(s.film, 0.5);
    const b = el("button", "roll"), c = el("canvas"), n = el("span", "", s.film.name); b.type = "button"; b.setAttribute("role", "option"); b.append(c, n); b.title = `${s.film.maker} ${s.film.name}: ${s.film.desc}`;
    const k = Math.min(window.devicePixelRatio || 1, 2), w = 74, h = 108; c.width = w * k; c.height = h * k;
    let t = 0, sp = 0, on = false;
    s.paint = () => { const g = c.getContext("2d"); g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, w, h); drawCan(g, 9, 2, h - 6, s.label, t); };
    const go = () => { t += sp; if (sp > 0 && t >= 1) { t = 0; sp = 0; on = false; } s.paint(); if (on) requestAnimationFrame(go); };
    b.onpointerenter = (e) => { if (!calm && e.pointerType === "mouse" && !on) { on = true; sp = 0.028; go(); } };
    b.onclick = () => take(i);
    s.paint(); s.button = b; box.append(b);
  });
  for (const [id, d] of [["left", -1], ["right", 1]]) $(id).onclick = () => box.scrollBy({ left: d * box.clientWidth * 0.7, behavior: "smooth" });
}

function take(i) {
  keep();
  from = shelf[i].file; film = read(shelf[i].text); film.wb = film.wb || "AS_SHOT";
  shelf.forEach((s, k) => { s.button.classList.toggle("on", k === i); s.button.setAttribute("aria-selected", k === i); });
  shelf[i].button.scrollIntoView({ inline: "center", block: "nearest", behavior: calm ? "auto" : "smooth" });
  swap();
}

/* ------------------------------------------------------ changing, undoing */

let stamp = 0;
function keep() { past.push(JSON.stringify(film)); if (past.length > 120) past.shift(); future.length = 0; buttons(); }
/* A drag is one step back, not a hundred. */
function change(fn) { const t = performance.now(); if (t - stamp > 700) keep(); stamp = t; fn(film); soon(); remember(); }
function back(a, b) { if (!a.length) return; b.push(JSON.stringify(film)); film = JSON.parse(a.pop()); stamp = 0; still(); changedAll(false); buttons(); }
function buttons() { $("undo").disabled = !past.length; $("redo").disabled = !future.length; }
$("undo").onclick = () => back(past, future); $("redo").onclick = () => back(future, past);
addEventListener("keydown", (e) => { if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "z" && !/INPUT/.test(document.activeElement.tagName)) { e.preventDefault(); e.shiftKey ? back(future, past) : back(past, future); } });
let rem; function remember() { clearTimeout(rem); rem = setTimeout(() => { try { localStorage.setItem("film", write(film)); } catch { } camera(); }, 350); }

function changedAll(jump) { fields(); pages(); newLabel(jump); render(); paintAll(); remember(); }
const widgets = [];
function paintAll() { widgets.forEach((w) => w.draw()); }

/* --------------------------------------------------------------- the bench */

const text = { name: (v) => (film.name = v), maker: (v) => (film.maker = v), desc: (v) => (film.desc = v), iso: (v) => (film.iso = clamp(parseInt(v) || 0, 0, 12800)) };
for (const id in text) $(id).addEventListener("input", (e) => { change(() => text[id](e.target.value)); newLabel(false); });
for (const id of ["accent", "accent2"]) $(id).addEventListener("input", (e) => { change(() => (film[id] = unhex(e.target.value))); newLabel(false); designs(); });
for (const k in KINDS) { const b = el("button", "chip", KINDS[k]); b.type = "button"; b.dataset.k = k; b.onclick = () => { change(() => { film.kind = k; if (k === "BW") film.bw = film.bw || [30, 59, 11]; else film.bw = null; }); newLabel(false); fields(); pages(); }; $("kinds").append(b); }
for (let i = 0; i < 8; i++) { const b = el("button", "design"); b.type = "button"; b.append(el("canvas")); b.setAttribute("role", "radio"); b.setAttribute("aria-label", "Design " + (i + 1)); b.onclick = () => { change(() => (film.label = i)); newLabel(false); spin = 0.03; roll(); designs(); }; $("labels").append(b); }
function designs() {
  [...$("labels").children].forEach((b, i) => {
    const c = b.firstChild, l = labelOf({ ...film, label: i, name: "", iso: 0, kind: "" }, 0.125); c.width = 60; c.height = 64;
    c.getContext("2d").drawImage(l, l.width * 0.27, 0, l.width * 0.46, l.height, 0, 0, 60, 64); b.classList.toggle("on", film.label === i); b.setAttribute("aria-checked", film.label === i);
  });
}
function fields() {
  $("name").value = film.name; $("maker").value = film.maker; $("desc").value = film.desc; $("iso").value = film.iso || "";
  $("accent").value = hex(film.accent); $("accent2").value = hex(film.accent2);
  [...$("kinds").children].forEach((b) => b.classList.toggle("on", b.dataset.k === film.kind)); designs();
}

/* --------------------------------------------------------------- the panel */

const K = (label, key, min, max, home, more = {}) => knob({ label, min, max, home, get: () => film[key], set: (v) => change(() => (film[key] = v)), ...more });
const A = (label, key, i, min, max, home, more = {}) => knob({ label, min, max, home, get: () => film[key][i], set: (v) => change(() => (film[key][i] = v)), ...more });
const plus = (v) => (v > 0 ? "+" : "") + v;
let page = 0;
const group = (title, about, ...kids) => { const s = el("section", "group"); s.append(el("h3", "", title)); if (about) s.append(el("p", "about", about)); s.append(...kids); return s; };
const row = (...w) => { const r = el("div", "knobs"); for (const x of w) { r.append(x.el); widgets.push(x); } return r; };

function tones() {
  const c = curves({ get: (k) => film[k], set: (k, p) => change(() => (film[k] = p)), histogram: () => histogram }); c.live = true; widgets.push(c);
  return [group("Curve", "Tap to add a point, drag it, throw it out to remove it.", c.el),
    group("Print", "", row(
      K("Exposure", "exposure", -2, 2, 0, { step: 0.05, show: (v) => plus(Math.round(v * 100) / 100) + " EV" }),
      K("Contrast", "contrast", 50, 160, 100), K("Sharpness", "sharp", 0, 100, 35)))];
}

function colors() {
  if (film.kind === "BW") {
    const look = [["No filter", [30, 59, 11]], ["Yellow", [40, 54, 6]], ["Orange", [58, 40, 2]], ["Red", [88, 14, -2]], ["Green", [16, 76, 8]], ["Blue", [6, 24, 70]]];
    const chips = el("div", "chips"); for (const [n, v] of look) { const b = el("button", "chip", n); b.type = "button"; b.onclick = () => { change(() => (film.bw = v.slice())); paintAll(); }; chips.append(b); }
    return [group("Filter on the lens", "Red makes skies dark and skin pale. Green does the opposite.", chips),
      group("What each color adds to the gray", "", row(A("Red", "bw", 0, -50, 150, 30), A("Green", "bw", 1, -50, 150, 59), A("Blue", "bw", 2, -50, 150, 11))),
      group("Tone", "Warm like an old print, or cold.", tints())];
  }
  const name = el("b", "", HUES[0]); let at = 0;
  const lum = knob({ label: "Brightness", min: 60, max: 140, home: 100, small: true, get: () => film.hueLum[at], set: (v) => change(() => (film.hueLum[at] = v)), show: (v) => v + " %" });
  const w = wheel({ get: (i) => ({ sat: film.hueSat[i], rot: film.hueRot[i], lum: film.hueLum[i] }), set: (i, v) => change(() => { film.hueSat[i] = v.sat; film.hueRot[i] = v.rot; }), chosen: (i) => { at = i; name.textContent = HUES[i]; lum.draw(); } });
  w.live = true; widgets.push(w, lum);
  const side = el("div", "side"); side.append(name, lum.el); const box = el("div", "wheelbox"); box.append(w.el, side);
  const layer = (r) => { const others = [0, 1, 2].filter((x) => x !== r), n = ["red", "green", "blue"];
    return others.map((c) => knob({ label: `${n[c]} into ${n[r]}`, min: -40, max: 40, home: 0, small: true, get: () => film.mix[r * 3 + c], set: (v) => change(() => { film.mix[r * 3 + c] = v; film.mix[r * 3 + r] = 100 - film.mix[r * 3 + others[0]] - film.mix[r * 3 + others[1]]; }) })); };
  const more = el("details", "more"), sum = el("summary", "", "The film's layers"); more.append(sum, el("p", "about", "Each layer of a real film also sees a little of the other colors. This is where films differ most."), row(...layer(0), ...layer(1), ...layer(2)));
  return [group("Six colors", "Pull a dot out for more of that color, around for another hue.", box),
    group("All of them", "", row(K("Color", "sat", 0, 200, 100), A("Pale shadows", "fade", 0, -50, 100, 41, { title: "How much color the darkest parts lose" }), A("Pale lights", "fade", 1, -50, 100, 55, { title: "How much color the brightest parts lose" }))),
    group("Tints", "", tints()), more];
}
function tints() { const r = el("div", "tints"); for (const [l, k] of [["Shadows", "splitSh"], ["Highlights", "splitHi"]]) { const t = tint({ label: l, get: () => film[k], set: (v) => change(() => (film[k] = v)) }); widgets.push(t); r.append(t.el); } return r; }

/* A little picture of the page's own, on the film. draw: paints the plain
 * print, one dot of it for one dot here. */
const bench = document.createElement("canvas"), benchPen = bench.getContext("2d", { willReadFrequently: true });
function strip(w, h, draw, only) {
  if (bench.width !== w || bench.height !== h) { bench.width = w; bench.height = h; }
  draw(benchPen, w, h);
  const at = core.lab_room(w * h * 4); memory().set(benchPen.getImageData(0, 0, w, h).data, at);
  if (only) core.lab_grain(at, w, h, 0, 0, 1, SEED); else core.lab_light(at, w, h, 1, 1);
  const im = only ? new ImageData(new Uint8ClampedArray(core.memory.buffer, at, w * h * 4).slice(), w, h) : expose(at, w, h, 0, 0, 1, 1);
  if (base) room();
  benchPen.putImageData(im, 0, 0); return bench;
}

function grains() {
  const p = pad({ label: "Grain", x: { label: "Coarser", min: 0, max: 100, get: () => film.grainSize, set: (v) => change(() => (film.grainSize = v)) }, y: { label: "Stronger", min: 0, max: 100, get: () => film.grain, set: (v) => change(() => (film.grain = v)) },
    back: (g, w, h) => {                /* the real thing, on gray, three times as large */
      const n = Math.ceil(w / 3), m = Math.ceil(h / 3);
      const im = strip(n, m, (q) => { const l = q.createLinearGradient(0, 0, n, 0); l.addColorStop(0, "#303030"); l.addColorStop(1, "#c4c4c4"); q.fillStyle = l; q.fillRect(0, 0, n, m); }, true);
      g.imageSmoothingEnabled = false; g.drawImage(im, 0, 0, n * 3, m * 3);
    } }); p.live = true; widgets.push(p);
  return [group("Grain", "Right is coarser, up is stronger. Hold the photo to see it life-size.", p.el)];
}

/* Lamps at night: where, and how large. */
const LAMPS = [[0.2, 0.34, 7], [0.47, 0.22, 4], [0.7, 0.5, 10], [0.36, 0.72, 3], [0.9, 0.26, 3], [0.55, 0.82, 2.5], [0.08, 0.8, 2.5]];
function glows() {
  const p = pad({ label: "Glow", cls: "night", x: { label: "Wider", min: 4, max: 40, get: () => film.halation[2], set: (v) => change(() => (film.halation[2] = v)) }, y: { label: "Brighter", min: 0, max: 300, get: () => film.halation[0], set: (v) => change(() => (film.halation[0] = v)) },
    back: (g, w, h) => {                /* what the film makes of them, life-size */
      w = Math.round(w); h = Math.round(h);
      g.drawImage(strip(w, h, (q) => {
        q.fillStyle = "#0b0c10"; q.fillRect(0, 0, w, h);
        for (const [x, y, r] of LAMPS) { const l = q.createRadialGradient(x * w, y * h, r * 0.7, x * w, y * h, r * 1.3); l.addColorStop(0, "#fff"); l.addColorStop(1, "rgba(255,240,214,0)"); q.fillStyle = l; q.beginPath(); q.arc(x * w, y * h, r * 1.3, 0, 7); q.fill(); }
      }), 0, 0, w, h);
    } }); p.live = true; widgets.push(p);
  const c = el("input"); c.type = "color"; c.value = hex(film.halTint); c.setAttribute("aria-label", "The glow's color"); c.oninput = () => change(() => (film.halTint = unhex(c.value)));
  const s = el("label", "swatch wide"); s.append(c, el("span", "", "Its color"));
  return [group("Glow around lights", "Light that bounces back from the film's base, in a ring. Red on cinema film, hardly there on others.", p.el, s),
    group("", "", row(A("Starts at", "halation", 1, 150, 252, 232, { title: "How bright a spot has to be" })))];
}

const parts = [["Tones", tones], ["Color", colors], ["Grain", grains], ["Glow", glows]];
parts.forEach(([n], i) => { const b = el("button", "", n); b.type = "button"; b.setAttribute("role", "tab"); b.onclick = () => { page = i; pages(); }; $("tabs").append(b); });
function pages() { widgets.length = 0; [...$("tabs").children].forEach((b, i) => { b.classList.toggle("on", i === page); b.setAttribute("aria-selected", i === page); }); $("pages").replaceChildren(...parts[page][1]()); }

/* ------------------------------------------------------- the camera's screen */

let shown = false, moving = false;
function camera() {
  const n = tell();
  core.shelf_empty(); core.shelf_put(mineName, textAt, n);
  for (const s of shelf) if (s.file !== "PLAIN.FLM") core.shelf_put(s.nameAt, s.at, s.bytes.length);
  core.shelf_open(mineName); turnLcd();
}
function turnLcd() { if (!moving) { moving = true; frameLcd(); } }
function frameLcd() {
  const more = core.shelf_draw(lcdAt);
  $("lcd").getContext("2d").putImageData(new ImageData(new Uint8ClampedArray(core.memory.buffer, lcdAt, 720 * 240 * 4).slice(), 720, 240), 0, 0);
  if (more) setTimeout(frameLcd, 55); else moving = false;
}
let ringAt = 0;
const dial = (k) => { core.shelf_key(k); ringAt += k === 2 ? 24 : -24; $("ring").style.setProperty("--r", ringAt + "deg"); turnLcd(); };
$("prev").onclick = () => dial(1); $("next").onclick = () => dial(2);
document.querySelector(".cam").addEventListener("wheel", (e) => { if (!e.target.closest(".dial")) return; e.preventDefault(); const t = performance.now(); if (t - (dial.t || 0) < 90) return; dial.t = t; dial(e.deltaY > 0 ? 2 : 1); }, { passive: false });

/* ---------------------------------------------------------- in and out */

const samples = [["flowers", "Flowers"], ["owl", "Owl"], ["coffee", "Coffee"], ["pad", "Launch pad at night"], ["station", "Space station"]];
async function sample(i) { [...$("photos").children].forEach((b, k) => b.classList.toggle("on", k === i)); await usePhoto(await (await fetch(`photos/${samples[i][0]}.jpg`)).blob(), ""); say(""); }
samples.forEach(([f, n], i) => { const b = el("button", "thumb"); b.type = "button"; b.style.backgroundImage = `url(photos/small/${f}.jpg)`; b.setAttribute("aria-label", n); b.title = n; b.onclick = () => sample(i); $("photos").append(b); });
{ const b = el("button", "thumb own", "Your photo"); b.type = "button"; b.title = "A .CR2 from a 5D, or any picture"; b.onclick = () => $("pick").click(); $("photos").append(b); }

async function takeFile(f) {
  if (/\.(flm|fs|txt)$/i.test(f.name)) {
    const r = read(await f.text()); if (!r.name) { toast("That doesn't look like a film."); return; }
    keep(); film = r; from = ""; shelf.forEach((s) => s.button.classList.remove("on")); swap(); toast(r.name + " is on the bench"); return;
  }
  [...$("photos").children].forEach((b) => b.classList.toggle("on", b.classList.contains("own"))); usePhoto(f, f.name);
}
for (const id of ["pick", "pickfilm"]) $(id).onchange = (e) => { if (e.target.files[0]) takeFile(e.target.files[0]); e.target.value = ""; };
$("open").onclick = () => $("pickfilm").click();
let depth = 0;
addEventListener("dragenter", (e) => { e.preventDefault(); depth++; document.body.classList.add("dropping"); });
addEventListener("dragleave", () => { if (--depth <= 0) { depth = 0; document.body.classList.remove("dropping"); } });
addEventListener("dragover", (e) => e.preventDefault());
addEventListener("drop", (e) => { e.preventDefault(); depth = 0; document.body.classList.remove("dropping"); if (e.dataTransfer.files[0]) takeFile(e.dataTransfer.files[0]); });

$("save").onclick = () => { save(new Blob([write(film)], { type: "text/plain" }), fileName(film)); spin = 0.12; out = 0; roll(); toast(`${fileName(film)} saved. Copy it into FILMBACK/FILMS on the card.`); };
$("share").onclick = async () => { const u = location.href.split("#")[0] + "#f=" + toLink(film); history.replaceState(null, "", u); try { await navigator.clipboard.writeText(u); toast("The link is copied. The whole film is in it."); } catch { toast("The link is in the address bar. The whole film is in it."); } };

$("dice").onclick = () => {
  keep();
  const any = (a) => a[Math.floor(Math.random() * a.length)], r = (a, b) => a + Math.random() * (b - a), i = (a, b) => Math.round(r(a, b));
  const base0 = any(shelf.filter((s) => s.file !== "PLAIN.FLM")), f = read(base0.text), h = r(0, 360), rgb = (h1, s, l) => { const q = (n) => { const k = (n + h1 / 30) % 12; return Math.round(255 * (l - s * Math.min(l, 1 - l) * Math.max(-1, Math.min(k - 3, 9 - k, 1)))); }; return [q(0), q(8), q(4)]; };
  const first = ["Velvet", "Harbor", "Copper", "Winter", "Marigold", "Static", "Juniper", "Neon", "Paper", "Desert", "Cobalt", "Ember", "Orchid", "Granite", "Honey", "Saffron", "Drizzle", "Lantern"], iso = any([50, 64, 100, 125, 160, 200, 250, 400, 500, 800, 1600]);
  f.name = `${any(first)} ${iso}`; f.maker = "Filmback"; f.iso = iso; f.desc = `A cousin of ${base0.film.name}`; f.accent = rgb(h, r(0.5, 0.9), r(0.35, 0.62)); f.accent2 = Math.random() < 0.4 ? [240, 236, 226] : rgb((h + any([150, 180, 210, 40])) % 360, 0.7, r(0.35, 0.75)); f.label = i(0, 7);
  f.contrast = i(88, 116); f.sat = clamp(f.sat + i(-18, 22), 30, 170); f.hueRot = f.hueRot.map((v) => clamp(v + i(-9, 9), -60, 60)); f.hueSat = f.hueSat.map((v) => clamp(v + i(-18, 18), 20, 190));
  const a = r(0, 6.28), s = r(0, 7), t = (x, k) => { const c = Math.cos(x) * k, d = Math.sin(x) * k; return [c, -c / 2 + 0.866 * d, -c / 2 - 0.866 * d].map(Math.round); }; f.splitSh = t(a, s); f.splitHi = t(a + 3.14 + r(-0.6, 0.6), s * 0.8);
  f.grain = clamp(Math.round(4 + Math.sqrt(iso) * r(0.5, 1.1)), 0, 90); f.grainSize = clamp(i(10, 24) + iso / 40, 8, 70); if (Math.random() < 0.3) { f.halation = [i(60, 190), i(200, 236), i(20, 32)]; f.halTint = any([[255, 60, 24], [255, 120, 40], [120, 160, 255], [255, 80, 140]]); }
  film = f; shelf.forEach((q) => q.button.classList.remove("on")); swap();
};

/* ---------------------------------------------------------------- begin */

await boot();
await Promise.all(["500", "600", "700"].map((w) => document.fonts.load(`${w} 20px "Barlow Semi Condensed"`)));
makeShelf(); buttons();
let start = 0, m = location.hash.match(/f=([\w-]+)/), stored = null;
try { stored = localStorage.getItem("film"); } catch { }
try { if (m) film = fromLink(m[1]); else if (stored) film = read(stored); else start = 1; } catch { start = 1; }
if (start) { film = read(shelf[0].text); shelf[0].button.classList.add("on"); }
fields(); pages(); newLabel(true);
await sample(0);
camera();
document.body.classList.add("ready");
