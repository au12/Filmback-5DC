/* lab.js - the Film Lab's page: choose a film, add photos, take the prints.
 * And make films of your own.
 *
 *     recipe.js    a film as an object and as text
 *     can.js       its cartridge
 *     controls.js  knobs, curves, wheel, pads
 *     engine.js    filmback.wasm, the camera's own engine and shelf; web/lab.c
 *     worker.js    the same engine beside the page, for prints and whole rolls
 *     roll.js      finding photos, the workers, and the zip
 *
 * GPL-2.0-or-later. Part of Filmback. */
import { blank, read, write, fileName, toLink, fromLink, KINDS, HUES } from "./recipe.js";
import { engine, bigness, SMALLEST } from "./engine.js";
import { labelOf, drawCan } from "./can.js";
import { el, sheet, drag, clamp, knob, curves, wheel, tint, pad } from "./controls.js";
import { work, forget, gather, sift, zip, isRaw, isFilm } from "./roll.js";

const $ = (id) => document.getElementById(id);
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
const hex = (c) => "#" + c.map((v) => Math.round(v).toString(16).padStart(2, "0")).join("");
const unhex = (s) => [1, 3, 5].map((i) => parseInt(s.slice(i, i + 2), 16));
const stored = (k) => { try { return localStorage.getItem(k); } catch { return null; } };
const store = (k, v) => { try { localStorage.setItem(k, v); } catch { /* then not */ } };

let film = blank();                     // the one on the bench
let shelf = [];                         // { file, text, film, label }
const past = [], future = [];
let making = false;                     // the page is at "Make a film"

/* ------------------------------------------------------------- the engine
 * Twice: eng for pictures, cam for cartridges and the camera's screen. */

const [eng, cam] = await Promise.all([engine(), engine()]);
let lcdAt, mineName;                                    // in cam, to stay
const scratchAt = eng.core.lab_room(900 * 700 * 4);     // in eng, for small things
eng.core.lab_keep();

async function boot() {
  const names = (await (await fetch("films/list.txt")).text()).split(/\s+/).filter(Boolean);
  const texts = await Promise.all(names.map(async (n) => (await fetch("films/" + n)).text()));
  shelf = names.map((file, i) => ({ file, text: texts[i], film: read(texts[i]) }));
  const enc = new TextEncoder();
  lcdAt = cam.core.lab_room(720 * 240 * 4);
  for (const s of shelf) { s.bytes = enc.encode(s.text); s.at = cam.put(s.bytes); s.nameAt = cam.put(enc.encode(s.file)); }
  mineName = cam.put(enc.encode("YOURFILM.FLM"));
  cam.core.lab_keep();
}

/* ------------------------------------------------------------ the settings
 * The camera's, for all prints. */

const opt = { wb: 0, even: 0, grain: true, glow: true, stamp: 0, small: 0 };
try { Object.assign(opt, JSON.parse(stored("prints") || "{}")); } catch { /* as they are */ }
const looks = () => (making ? {} : opt);                // the knobs show the film as it is
const ev100 = (p) => Math.trunc((p.ev * 100) / 3);

/* The plain print that films are put on. If the light is to be the film's, it
 * has to know which. */
const plainText = () => `NAME Plain\n${opt.wb && film.wb ? "WB " + film.wb + "\n" : ""}`;

/* -------------------------------------------------------------- the photo */

const after = $("after"), ghost = el("canvas"), before = $("before"), loupe = $("loupe"), print = $("print");
ghost.style.cssText = "opacity: 0; pointer-events: none"; after.after(ghost);
let W = 0, H = 0, base = null, big = 3, large = null, now = null, evIs = 0, meter = 0;
let inAt, outAt, loupeAt;
const LOUPE = 640;

/* bitmap: a plain print. Shown at 1400 across; the loupe has all of it. */
function lay(bitmap, p, ev) {
  const side = Math.max(bitmap.width, bitmap.height), k = SMALLEST / side;
  W = Math.round(bitmap.width * k); H = Math.round(bitmap.height * k);
  for (const c of [after, ghost, before]) { c.width = W; c.height = H; }
  const g = before.getContext("2d", { willReadFrequently: true }); g.imageSmoothingQuality = "high"; g.drawImage(bitmap, 0, 0, W, H);
  base = g.getImageData(0, 0, W, H); evIs = ev; big = bigness(W, H);
  large = document.createElement("canvas"); const q = Math.min(1, (big * Math.max(W, H)) / side);
  large.width = Math.round(bitmap.width * q); large.height = Math.round(bitmap.height * q);
  large.getContext("2d").drawImage(bitmap, 0, 0, large.width, large.height); bitmap.close();
  print.style.aspectRatio = `${W} / ${H}`; $("frame").classList.toggle("tall", H > W);
  eng.core.lab_clear(); inAt = eng.core.lab_room(W * H * 4); outAt = eng.core.lab_room(W * H * 4); loupeAt = eng.core.lab_room(LOUPE * LOUPE * 4);
  eng.memory().set(base.data, inAt);
  meter = p.raw ? 0 : eng.core.lab_meter(inAt, W, H);
}

/* What a finished picture still needs, and what a raw's plain print was not
 * made with yet. */
const view = (more) => ({ ev: ev100(now) - evIs + (!now.raw && opt.even ? meter : 0), big, all: [W * big, H * big], date: now.date, turned: now.turned, seed: now.seed, ...more });

let histogram = null;
function render() {
  if (!base) return;
  eng.film(write(film));
  eng.memory().copyWithin(outAt, inAt, inAt + W * H * 4);
  eng.expose(outAt, W, H, looks(), view({ light: true }));
  const im = eng.pixels(outAt, W, H);
  after.getContext("2d").putImageData(im, 0, 0);
  if (!making) return;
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
  const left = fading ? +getComputedStyle(ghost).opacity : 0, was = document.createElement("canvas"), g = was.getContext("2d");
  was.width = W; was.height = H; g.drawImage(after, 0, 0);
  if (left) { g.globalAlpha = left; g.drawImage(ghost, 0, 0); }
  still();
  ghost.getContext("2d").drawImage(was, 0, 0);
  changedAll(true);
  const f = fading = ghost.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 200 });
  f.onfinish = () => { if (fading === f) fading = null; };
}
function still() { if (fading) fading.cancel(); fading = null; }

function say(t) { $("say").textContent = t; }
function toast(t) { const b = $("toast"); b.textContent = t; b.classList.add("on"); clearTimeout(toast.t); toast.t = setTimeout(() => b.classList.remove("on"), 3200); }
function save(blob, name) { const a = el("a"); a.href = URL.createObjectURL(blob); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }

/* before and after */
let cut = 0;
function split(v) { cut = clamp(v, 0, 1); before.style.clipPath = `inset(0 ${100 - cut * 100}% 0 0)`; $("split").style.left = cut * 100 + "%"; $("split").setAttribute("aria-valuenow", Math.round(cut * 100)); }
drag($("split"), (x, y, first, e) => { const r = print.getBoundingClientRect(); split((e.clientX - r.left) / r.width); });
$("split").addEventListener("keydown", (e) => { const k = { ArrowLeft: -0.05, ArrowRight: 0.05 }[e.key]; if (k) { e.preventDefault(); e.stopPropagation(); split(cut + k); } });

/* The loupe: one dot of the finished print, one dot of the screen. Grain and
 * glow belong to the print and stay where they are when the loupe moves. */
function look(x, y) {
  const S = loupe.clientWidth || 220, r = print.getBoundingClientRect(), n = Math.min(LOUPE, Math.round(S * Math.min(window.devicePixelRatio || 1, 2)));
  if (loupe.width !== n) loupe.width = loupe.height = n;
  const at = (v, all, dots) => Math.round(clamp((v / all) * dots - n / 2, 0, dots - n));
  const x0 = at(x, r.width, W * big), y0 = at(y, r.height, H * big), q = large.width / (W * big);
  const g = loupe.getContext("2d", { willReadFrequently: true }); g.imageSmoothingQuality = "high";
  g.drawImage(large, x0 * q, y0 * q, n * q, n * q, 0, 0, n, n);
  eng.memory().set(g.getImageData(0, 0, n, n).data, loupeAt);
  eng.expose(loupeAt, n, n, looks(), view({ x0, y0, big: 1 }));
  g.putImageData(eng.pixels(loupeAt, n, n), 0, 0);
  loupe.style.transform = `translate(${x - S / 2}px, ${y - S / 2}px)`;
}
let looking = 0;
print.addEventListener("pointerdown", (e) => { if (e.target.closest(".split") || !base) return; const r = print.getBoundingClientRect(); looking = 1; loupe.classList.add("on"); print.setPointerCapture(e.pointerId); look(e.clientX - r.left, e.clientY - r.top); });
print.addEventListener("pointermove", (e) => { if (!looking) return; const r = print.getBoundingClientRect(); look(clamp(e.clientX - r.left, 0, r.width), clamp(e.clientY - r.top, 0, r.height)); });
for (const n of ["pointerup", "pointercancel"]) print.addEventListener(n, () => { looking = 0; loupe.classList.remove("on"); });

/* ------------------------------------------------------------- the photos
 *
 * A photo: { name, file, raw, seed, ev: thirds of a stop, out: left out,
 * thumb: a small plain one, date, turned, cell }. The samples are photos too. */

const SAMPLES = [["cat", "Cat"], ["flowers", "Flowers"], ["owl", "Owl"], ["coffee", "Coffee"], ["pad", "Launch pad at night"], ["station", "Space station"]];
const today = (() => { const d = new Date(), t = (v) => String(v).padStart(2, "0"); return `${d.getFullYear()}:${t(d.getMonth() + 1)}:${t(d.getDate())} 12:00:00`; })();
const samples = SAMPLES.map(([f, name], i) => ({ name, sample: f, seed: i + 7, ev: 0, out: false, date: today, turned: 0 }));
let photos = samples;
const own = () => photos !== samples, wanted = () => photos.filter((p) => !p.out && !p.bad);

const plains = new Map();               // the last few plain prints of raws
async function plainOf(p) {
  if (!p.raw) { if (!p.file) p.file = await (await fetch(`photos/${p.sample}.jpg`)).blob(); return { blob: p.file, ev: 0 }; }
  const o = { wb: opt.wb, even: opt.even, ev: ev100(p) }, key = [p.id, plainText(), o.even, o.ev].join("|");
  let r = plains.get(key);
  if (!r) { r = { ...await work("plain", { file: p.file, text: plainText(), o }, true), ev: o.ev }; plains.set(key, r); if (plains.size > 10) plains.delete(plains.keys().next().value); }
  p.date = r.date; p.turned = r.turned;
  return r;
}

let showing = 0;
async function show(p, again) {
  const my = ++showing, slow = setTimeout(() => $("busy").classList.add("on"), again ? 600 : 150);
  if (!again) {
    aim = p; photos.forEach((q) => { q.cell.classList.toggle("on", q === p); q.cell.setAttribute("aria-selected", q === p); });
    p.cell.scrollIntoView({ block: "nearest", inline: "nearest" });
    controls();
  }
  try {
    const r = await plainOf(p), bitmap = await createImageBitmap(r.blob);
    if (my !== showing) return;
    now = p; still(); lay(bitmap, p, r.ev); if (!again) split(0); render(); paintAll();
    if (!again) say(p.sample ? "" : p.raw ? "" : photos.length > 1 ? "" : "A finished picture gets the film on top. A raw from a 5D gets the camera's own print, dot for dot.");
  } catch (e) {
    if (my !== showing) return;
    p.bad = e.message; cellOf(p); controls(); say(`${p.name}: ${e.message}. Raws from the first Canon EOS 5D work, and finished pictures.`);
  } finally { clearTimeout(slow); if (my === showing) $("busy").classList.remove("on"); }
}
let aim = null;                         // the chosen one; `now` is the one that is there already

/* ---- the contact sheet */

async function thumbOf(p) {
  try {
    if (p.sample) {
      const b = await createImageBitmap(await (await fetch(`photos/small/${p.sample}.jpg`)).blob()), g = new OffscreenCanvas(b.width, b.height).getContext("2d"); g.drawImage(b, 0, 0);
      p.thumb = g.getImageData(0, 0, b.width, b.height);
    } else {
      const r = await work("look", { file: p.file, raw: p.raw, text: plainText(), o: { wb: opt.wb, even: opt.even } });
      p.thumb = r.im; p.date = r.date || p.date; p.turned = r.turned;
    }
    if (!p.raw) { eng.memory().set(p.thumb.data, scratchAt); p.meter = eng.core.lab_meter(scratchAt, p.thumb.width, p.thumb.height); }
    sheetSoon();
  } catch (e) { if (e.message !== "stopped") { p.bad = e.message; cellOf(p); controls(); } }
}

/* Every small one on the film that is chosen, a few at a time. */
let sheetAt = 0, sheetTimer = 0;
function sheetSoon(ms = 0) { clearTimeout(sheetTimer); sheetAt = 0; sheetTimer = setTimeout(someThumbs, ms); }
const small = document.createElement("canvas");
function someThumbs() {
  eng.film(write(film)); const end = performance.now() + 10;
  while (sheetAt < photos.length && performance.now() < end) paintThumb(photos[sheetAt++]);
  if (sheetAt < photos.length) sheetTimer = setTimeout(someThumbs, 0);
}
function paintThumb(p) {
  if (!p.thumb || !p.cell) return;
  const { width: w, height: h, data } = p.thumb, c = p.cell.firstChild, g = c.getContext("2d"), side = p.raw && (p.turned === 6 || p.turned === 8), a = side ? h : w, b = side ? w : h;
  eng.memory().set(data, scratchAt);
  const ev = ev100(p) + (!p.raw && opt.even ? p.meter || 0 : 0); if (ev) eng.core.lab_lighter(scratchAt, w * h, ev);
  eng.core.lab_colors(scratchAt, scratchAt, w * h);
  small.width = w; small.height = h; small.getContext("2d").putImageData(eng.pixels(scratchAt, w, h), 0, 0);
  const k = p.sample ? Math.max(c.width / a, c.height / b) : Math.min(c.width / a, c.height / b);
  g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, c.width, c.height); g.imageSmoothingQuality = "high";
  g.translate(c.width / 2, c.height / 2); if (p.raw) g.rotate({ 3: 180, 6: 90, 8: 270 }[p.turned] * Math.PI / 180 || 0); g.scale(k, k); g.drawImage(small, -w / 2, -h / 2);
}

const THIRDS = ["", "\u2153", "\u2154"];
const thirds = (v) => (v ? (v > 0 ? "+" : "\u2212") + (Math.trunc(Math.abs(v) / 3) || "") + THIRDS[Math.abs(v) % 3] : "0");
const X = '<svg viewBox="0 0 60 40" aria-hidden="true"><path d="M5 6c14 9 33 19 50 29M54 4C40 14 20 26 6 36"/></svg>';
function cellOf(p) {
  if (!p.cell) {
    p.cell = el("button", "cell"); p.cell.type = "button"; p.cell.setAttribute("role", "option");
    const c = el("canvas"); c.width = 216; c.height = 144;
    p.cell.append(c, el("span", "no"), el("span", "mark")); p.cell.insertAdjacentHTML("beforeend", X);
    p.cell.onclick = () => { if (aim !== p) show(p); };
    p.cell.ondblclick = () => { if (own() && photos.length > 1) leave(p); };
  }
  p.cell.children[1].textContent = p.sample ? "" : photos.indexOf(p) + 1;
  p.cell.children[2].textContent = p.bad ? "no print" : p.ev ? thirds(p.ev) : "";
  p.cell.title = p.name + (p.bad ? ": " + p.bad : ""); p.cell.setAttribute("aria-label", p.name + (p.out ? ", left out" : ""));
  p.cell.classList.toggle("out", p.out); p.cell.classList.toggle("bad", !!p.bad); p.cell.classList.toggle("done", !!p.done);
}
function layOut() {
  const box = $("photos"); box.classList.toggle("sheet", own()); box.replaceChildren(...photos.map((p) => { cellOf(p); return p.cell; }));
  $("clear").hidden = !own(); $("add").textContent = own() ? "Add more" : "Add photos";
}

let ids = 0;
async function add(files) {
  const found = sift(files); let at = photos.length;
  if (!found.length) { toast(files.length ? "There are no photos in there." : "That can't be read."); return; }
  if (working) { toast("Wait until this roll is done, or stop it."); return; }
  if (!own()) { photos = []; at = 0; }
  const have = new Set(photos.map((p) => p.name + p.file.size + p.file.lastModified));
  for (const f of found) if (!have.has(f.name + f.file.size + f.file.lastModified)) photos.push({ ...f, id: ++ids, ev: 0, out: false, date: "", turned: 0 });
  layOut(); if (at < photos.length) show(photos[at]);
  say(photos.length > 1 ? `${photos.length} photos. Choose one to look at it.` : "");
  photos.slice(at).forEach(thumbOf);
}
$("clear").onclick = () => { if (working) return; forget("look"); photos = samples; plains.clear(); layOut(); sheetSoon(); say(""); $("result").textContent = ""; show(samples[0]); };
$("add").onclick = () => $("pick").click(); $("folder").onclick = () => $("pickfolder").click();

function leave(p) { p.out = !p.out; p.done = false; cellOf(p); controls(); }
function lighter(p, by) { const v = clamp(p.ev + by, -6, 6); if (v === p.ev) return; setEv(p, v); controls(); if (now === p) { still(); render(); again(); } }
function setEv(p, v) { p.ev = v; p.done = false; cellOf(p); eng.film(write(film)); paintThumb(p); }
/* A raw is developed anew for it: there is more in it than in its plain print. */
let later = 0;
function again() { clearTimeout(later); if (aim && aim.raw) later = setTimeout(() => show(aim, true), 350); }

/* ------------------------------------------------------------- the prints */

let working = null;
const plural = (n, w) => `${n} ${w}${n === 1 ? "" : "s"}`;

function controls() {
  const p = aim, many = own() && photos.length > 1, n = wanted().length; if (!p) return;
  $("who").textContent = p.name; $("ev").textContent = thirds(p.ev); $("darker").disabled = p.ev <= -6; $("lighter").disabled = p.ev >= 6;
  $("skip").hidden = !many; $("skip").textContent = p.out ? "Take it back in" : "Leave it out";
  $("all").hidden = !many || photos.every((q) => q.ev === p.ev);
  const go = $("print-go"); go.classList.toggle("stop", !!working); go.disabled = working ? working.stop : many ? !n : !!p.bad;
  go.textContent = working ? "Stop" : many ? `Develop ${plural(n, "photo")}` : "Save this print";
  $("print-one").hidden = !many || !!working; $("print-one").disabled = !!p.bad; $("print-one").textContent = "Only this one";
  $("print-folder").hidden = !many || !!working || !window.showDirectoryPicker; $("print-folder").disabled = !n; $("print-folder").textContent = "Into a folder";
}
{ const b = el("button", "quiet"); b.id = "all"; b.type = "button"; b.textContent = "The same for all"; b.onclick = () => { photos.forEach((q) => setEv(q, aim.ev)); controls(); }; $("one").append(b); }
$("darker").onclick = () => lighter(aim, -1); $("lighter").onclick = () => lighter(aim, 1); $("skip").onclick = () => leave(aim);

const SETTINGS = [
  ["White balance", "wb", [[0, "The camera's"], [1, "The film's"]], "For raws. Daylight film turns lamps orange, as it did."],
  ["Even out brightness", "even", [[0, "Off"], [1, "On"]], "Lifts dark photos, calms bright ones, as photo labs did."],
  ["Grain", "grain", [[true, "On"], [false, "Off"]]],
  ["Glow around lights", "glow", [[true, "On"], [false, "Off"]]],
  ["Date", "stamp", [[0, "Off"], [1, "'98 12 24", "d1"], [2, "12 24 '98", "d2"], [3, "98.12.24", "d3"]], "Burned into the corner, as a film camera's date back did."],
  ["Files", "small", [[0, "Finest"], [1, "Smaller"]]],
];
for (const [name, key, choices, about] of SETTINGS) {
  const row = el("div", "set"), seg = el("div", "seg"); seg.setAttribute("role", "radiogroup"); seg.setAttribute("aria-label", name); if (about) row.title = about;
  for (const [v, t, cls] of choices) {
    const b = el("button", cls || "", t); b.type = "button"; b.setAttribute("role", "radio");
    b.onclick = () => { if (opt[key] === v) return; opt[key] = v; store("prints", JSON.stringify(opt)); marks(); changedSetting(key); };
    b.is = () => { b.classList.toggle("on", opt[key] === v); b.setAttribute("aria-checked", opt[key] === v); }; seg.append(b);
  }
  row.append(el("span", "", name), seg); $("settings").append(row);
}
function marks() { document.querySelectorAll("#settings .seg button").forEach((b) => b.is()); }
marks();
function changedSetting(key) {
  photos.forEach((p) => { if (p.done) { p.done = false; cellOf(p); } });
  if (key === "wb" || key === "even") { forget("look"); if (own()) photos.forEach((p) => { if (!p.bad) thumbOf(p); }); sheetSoon(); if (aim && aim.raw) { show(aim, true); return; } }
  still(); render();
}

const filmName = () => film.name.replace(/[^\w .+-]/g, "").trim() || "film";
const job = (p) => ({ file: p.file, raw: p.raw, text: write(film), seed: p.seed, date: p.date, o: { wb: opt.wb, even: opt.even, grain: opt.grain, glow: opt.glow, stamp: opt.stamp, quality: opt.small ? 84 : 92, ev: ev100(p) } });
const bare = (p) => p.name.replace(/\.[^.]+$/, "");
const result = (t) => { $("result").textContent = t; };

async function one(p) {
  if (working) return;
  working = { stop: true }; controls(); result("Printing...");
  try {
    if (!p.file) await plainOf(p);
    const t = performance.now(), r = await work("print", job(p), true);
    save(r.blob, `${bare(p)} ${filmName()}.jpg`); p.done = own(); cellOf(p);
    result(`Printed in ${((performance.now() - t) / 1000).toFixed(1)} s.${p.raw ? " The camera needs about 18." : ""}`);
  } catch (e) { result(`${p.name}: ${e.message}.`); }
  working = null; controls();
}

/* All that aren't left out. into: a folder, or nothing for a zip. */
async function whole(into) {
  const list = wanted(), names = new Set(), prints = [], bad = [], t = performance.now(), title = filmName(); let n = 0, bytes = 0, where = into;
  working = { stop: false }; photos.forEach((p) => { p.done = false; cellOf(p); });
  $("bar").hidden = false; const bar = (v) => { $("bar").firstElementChild.style.width = v * 100 + "%"; }; bar(0); controls(); result(`0 of ${list.length}`);
  if (into) for (let k = 1; ; k++) { const nm = k > 1 ? `${title} ${k}` : title; try { await into.getDirectoryHandle(nm); } catch { where = await into.getDirectoryHandle(nm, { create: true }); break; } }
  const free = (p) => { let k = 1, nm; do nm = bare(p) + (k > 1 ? "-" + k : "") + ".JPG"; while (k++, names.has(nm.toUpperCase())); names.add(nm.toUpperCase()); return nm; };
  await Promise.all(list.map((p, i) => { const name = free(p); return work("print", job(p)).then(async (r) => {
    if (into) { const f = await (await where.getFileHandle(name, { create: true })).createWritable(); await f.write(r.blob); await f.close(); prints.push(1); }
    else { prints[i] = { name: `${title}/${name}`, ...r }; bytes += r.size; }
    p.done = true; cellOf(p); bar(++n / list.length); if (!working.stop) result(`${n} of ${list.length}`);
  }).catch((e) => { if (e.message !== "stopped") { n++; bad.push(p); if (!into || !/^(NotAllowed|Quota)/.test(e.name)) p.bad = e.message; cellOf(p); } }); }));
  const got = prints.filter(Boolean), s = Math.max(1, Math.round((performance.now() - t) / 1000));
  if (!into && got.length) {            /* a zip holds up to 4 GB */
    let part = [], size = 0, k = 1; const more = bytes > 3.5e9, out = () => { save(zip(part), `${title}${more ? " " + k++ : ""}.zip`); part = []; size = 0; };
    for (const g of got) { if (size + g.size > 3.5e9) out(); part.push(g); size += g.size; }
    out();
  }
  result(`${working.stop ? "Stopped. " : ""}${plural(got.length, "print")} in ${s} s${got.length ? (into ? `, in the folder ${where.name}` : ", in a zip") : ""}.${bad.length ? ` No print from ${bad.slice(0, 3).map((p) => p.name).join(", ")}${bad.length > 3 ? ` and ${bad.length - 3} more` : ""}.` : ""}`);
  working = null; $("bar").hidden = true; controls();
}
$("print-go").onclick = () => { if (working) { working.stop = true; forget("print"); result("Stopping..."); controls(); } else if (own() && photos.length > 1) whole(); else one(aim); };
$("print-one").onclick = () => one(aim);
$("print-folder").onclick = async () => { let d; try { d = await window.showDirectoryPicker({ mode: "readwrite" }); } catch { return; } whole(d); };

addEventListener("keydown", (e) => {
  if (making || e.ctrlKey || e.metaKey || e.altKey || /INPUT|SELECT|TEXTAREA/.test(document.activeElement.tagName) || !aim) return;
  const i = photos.indexOf(aim), to = { ArrowLeft: i - 1, ArrowRight: i + 1 }[e.key];
  if (to !== undefined) { if (photos[to]) { e.preventDefault(); show(photos[to]); photos[to].cell.focus({ preventScroll: true }); } }
  else if (e.key === "+" || e.key === "=") lighter(aim, 1); else if (e.key === "-") lighter(aim, -1);
  else if (e.key.toLowerCase() === "x" && own() && photos.length > 1) leave(aim);
});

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
function newLabel(jump) { label = labelOf(cam, film); document.documentElement.style.setProperty("--a", hex(readable(film.accent))); if (jump && !calm) { spin = 0.115; out = 0; } else if (jump) out = wantOut; roll(); paintCan(); }
/* on black, a dark color needs some help */
function readable(c) { const l = (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000, t = l < 95 ? (95 - l) / (255 - l) : 0; return c.map((v) => v + (255 - v) * t); }

/* ------------------------------------------------------------- the shelf */

function makeShelf() {
  const box = $("shelf");
  shelf.forEach((s, i) => {
    s.label = labelOf(cam, s.film, 512);
    const b = el("button", "roll"), c = el("canvas"), n = el("span", "", s.film.name); b.type = "button"; b.setAttribute("role", "option"); b.append(c, n); b.title = `${s.film.maker} ${s.film.name}: ${s.film.desc}`;
    const k = Math.min(window.devicePixelRatio || 1, 2), w = 74, h = 108; c.width = w * k; c.height = h * k;
    let t = 0, sp = 0, on = false;
    s.paint = () => { const g = c.getContext("2d"); g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, w, h); drawCan(g, 8, 2, h - 6, s.label, t); };
    const go = () => { t += sp; if (sp > 0 && t >= 1) { t = 0; sp = 0; on = false; } s.paint(); if (on) requestAnimationFrame(go); };
    b.onpointerenter = (e) => { if (!calm && e.pointerType === "mouse" && !on) { on = true; sp = 0.028; go(); } };
    b.onclick = () => take(i);
    s.paint(); s.button = b; box.append(b);
  });
  for (const [id, d] of [["left", -1], ["right", 1]]) $(id).onclick = () => box.scrollBy({ left: d * box.clientWidth * 0.7, behavior: "smooth" });
}

function onShelf(i) { shelf.forEach((s, k) => { s.button.classList.toggle("on", k === i); s.button.setAttribute("aria-selected", k === i); }); }
/* Another film: the prints that are done were on the last one. */
function fresh() { if (!working) photos.forEach((p) => { if (p.done) { p.done = false; cellOf(p); } }); }
function take(i) {
  keep(); film = read(shelf[i].text); film.wb = film.wb || "AS_SHOT"; onShelf(i);
  shelf[i].button.scrollIntoView({ inline: "center", block: "nearest", behavior: calm ? "auto" : "smooth" });
  fresh(); swap();
  if (opt.wb && own() && !making) changedSetting("wb");
}

/* ------------------------------------------------------ changing, undoing */

let last = 0;
function keep() { past.push(JSON.stringify(film)); if (past.length > 120) past.shift(); future.length = 0; buttons(); }
/* A drag is one step back, not a hundred. */
function change(fn) { const t = performance.now(); if (t - last > 700) keep(); last = t; fn(film); soon(); remember(); sheetSoon(300); }
function back(a, b) { if (!a.length) return; b.push(JSON.stringify(film)); film = JSON.parse(a.pop()); last = 0; still(); changedAll(false); buttons(); }
function buttons() { $("undo").disabled = !past.length; $("redo").disabled = !future.length; }
$("undo").onclick = () => back(past, future); $("redo").onclick = () => back(future, past);
addEventListener("keydown", (e) => { if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "z" && !/INPUT/.test(document.activeElement.tagName)) { e.preventDefault(); e.shiftKey ? back(future, past) : back(past, future); } });
let rem; function remember() { clearTimeout(rem); rem = setTimeout(() => { try { localStorage.setItem("film", write(film)); } catch { } if (making) camera(); }, 350); }

function changedAll(jump) { fields(); pages(); newLabel(jump); render(); paintAll(); remember(); sheetSoon(); }
const widgets = [];
function paintAll() { widgets.forEach((w) => w.draw()); }

/* --------------------------------------------------------------- the bench */

const text = { name: (v) => { film.name = v; film.words = ""; }, maker: (v) => (film.maker = v), desc: (v) => (film.desc = v), iso: (v) => (film.iso = clamp(parseInt(v) || 0, 0, 12800)) };
for (const id in text) $(id).addEventListener("input", (e) => { change(() => text[id](e.target.value)); newLabel(false); });
for (const id of ["accent", "accent2"]) $(id).addEventListener("input", (e) => { change(() => (film[id] = unhex(e.target.value))); newLabel(false); designs(); });
for (const k in KINDS) { const b = el("button", "chip", KINDS[k]); b.type = "button"; b.dataset.k = k; b.onclick = () => { change(() => { film.kind = k; if (k === "BW") film.bw = film.bw || [30, 59, 11]; else film.bw = null; }); newLabel(false); fields(); pages(); }; $("kinds").append(b); }
/* Eight designs for films of your own, and the one the film came with. */
let came = 0;
for (let i = 0; i < 9; i++) { const b = el("button", "design"); b.type = "button"; b.append(el("canvas")); b.setAttribute("role", "radio"); b.setAttribute("aria-label", i < 8 ? "Design " + (i + 1) : "The one it came with"); b.onclick = () => { change(() => (film.label = i < 8 ? i : came)); newLabel(false); spin = 0.03; roll(); designs(); }; $("labels").append(b); }
function designs() {
  if (film.label > 7) came = film.label;
  [...$("labels").children].forEach((b, i) => {
    const n = i < 8 ? i : came; b.hidden = i === 8 && came < 8; if (b.hidden) return;
    const c = b.firstChild, l = labelOf(cam, { ...film, label: n }, 256); c.width = 60; c.height = 62;
    c.getContext("2d").drawImage(l, l.width * 0.3, 0, l.width * 0.4, l.height, 0, 0, 60, 62); b.classList.toggle("on", film.label === n); b.setAttribute("aria-checked", film.label === n);
  });
}
function fields() {
  $("name").value = film.name; $("maker").value = film.maker; $("desc").value = film.desc; $("iso").value = film.iso || "";
  $("film-name").textContent = film.name; $("film-maker").textContent = [film.maker, film.iso ? "ISO " + film.iso : "", KINDS[film.kind]].filter(Boolean).join("  \u00b7  "); $("film-desc").textContent = film.desc;
  $("accent").value = hex(film.accent); $("accent2").value = hex(film.accent2);
  [...$("kinds").children].forEach((b) => b.classList.toggle("on", b.dataset.k === film.kind)); if (making) designs();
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
  eng.memory().set(benchPen.getImageData(0, 0, w, h).data, scratchAt);
  if (only) eng.core.lab_grain(scratchAt, w, h, 0, 0, 1, 7); else eng.expose(scratchAt, w, h, {}, { big: 1, light: true, which: 1, all: [w, h], seed: 7 });
  const im = eng.pixels(scratchAt, w, h);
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
  const n = cam.film(write(film)), core = cam.core;
  core.shelf_empty(); core.shelf_put(mineName, cam.textAt, n);
  for (const s of shelf) if (s.file !== "PLAIN.FLM") core.shelf_put(s.nameAt, s.at, s.bytes.length);
  core.shelf_open(mineName); turnLcd();
}
function turnLcd() { if (!moving) { moving = true; frameLcd(); } }
function frameLcd() {
  const more = cam.core.shelf_draw(lcdAt);
  $("lcd").getContext("2d").putImageData(cam.pixels(lcdAt, 720, 240), 0, 0);
  if (more) setTimeout(frameLcd, 55); else moving = false;
}
let ringAt = 0;
const dial = (k) => { cam.core.shelf_key(k); ringAt += k === 2 ? 24 : -24; $("ring").style.setProperty("--r", ringAt + "deg"); turnLcd(); };
$("prev").onclick = () => dial(1); $("next").onclick = () => dial(2);
document.querySelector(".cam").addEventListener("wheel", (e) => { if (!e.target.closest(".dial")) return; e.preventDefault(); const t = performance.now(); if (t - (dial.t || 0) < 90) return; dial.t = t; dial(e.deltaY > 0 ? 2 : 1); }, { passive: false });

/* ---------------------------------------------------------- in and out */

function mode(make) {
  making = make; document.body.classList.toggle("make", make); document.body.classList.toggle("develop", !make);
  for (const [id, on] of [["mode-make", make], ["mode-develop", !make]]) { $(id).classList.toggle("on", on); $(id).setAttribute("aria-selected", on); }
  fields(); still(); render(); paintAll(); paintCan(); if (make) camera();
}
$("mode-make").onclick = $("change").onclick = () => mode(true); $("mode-develop").onclick = () => mode(false);

async function takeFiles(files) {
  const f = [...files].find((x) => isFilm(x.name));
  if (f && (files.length === 1 || !sift(files).length)) {
    const r = read(await f.text()); if (!r.name) { toast("That doesn't look like a film."); return; }
    keep(); film = r; onShelf(-1); fresh(); swap(); toast(r.name + " is loaded"); return;
  }
  add([...files]);
}
for (const id of ["pick", "pickfolder", "pickfilm"]) $(id).onchange = async (e) => { const f = [...e.target.files]; e.target.value = ""; if (f.length) takeFiles(f); };
$("open").onclick = () => $("pickfilm").click();
let depth = 0;
addEventListener("dragenter", (e) => { e.preventDefault(); depth++; document.body.classList.add("dropping"); });
addEventListener("dragleave", () => { if (--depth <= 0) { depth = 0; document.body.classList.remove("dropping"); } });
addEventListener("dragover", (e) => e.preventDefault());
addEventListener("drop", async (e) => { e.preventDefault(); depth = 0; document.body.classList.remove("dropping"); const plain = [...e.dataTransfer.files], f = await gather(e.dataTransfer.items); if (f.length || plain.length) takeFiles(f.length ? f : plain); });

$("save").onclick = () => { save(new Blob([write(film)], { type: "text/plain" }), fileName(film)); spin = 0.12; out = 0; roll(); toast(`${fileName(film)} saved. Copy it into FILMBACK/FILMS on the card.`); };
$("share").onclick = async () => { const u = location.href.split("#")[0] + "#f=" + toLink(film); history.replaceState(null, "", u); try { await navigator.clipboard.writeText(u); toast("The link is copied. The whole film is in it."); } catch { toast("The link is in the address bar. The whole film is in it."); } };

$("dice").onclick = () => {
  keep();
  const any = (a) => a[Math.floor(Math.random() * a.length)], r = (a, b) => a + Math.random() * (b - a), i = (a, b) => Math.round(r(a, b));
  const base0 = any(shelf.filter((s) => s.file !== "PLAIN.FLM")), f = read(base0.text), h = r(0, 360), rgb = (h1, s, l) => { const q = (n) => { const k = (n + h1 / 30) % 12; return Math.round(255 * (l - s * Math.min(l, 1 - l) * Math.max(-1, Math.min(k - 3, 9 - k, 1)))); }; return [q(0), q(8), q(4)]; };
  const first = ["Velvet", "Harbor", "Copper", "Winter", "Marigold", "Static", "Juniper", "Neon", "Paper", "Desert", "Cobalt", "Ember", "Orchid", "Granite", "Honey", "Saffron", "Drizzle", "Lantern"], iso = any([50, 64, 100, 125, 160, 200, 250, 400, 500, 800, 1600]);
  f.name = `${any(first)} ${iso}`; f.maker = "Filmback"; f.iso = iso; f.desc = `A cousin of ${base0.film.name}`; f.accent = rgb(h, r(0.5, 0.9), r(0.35, 0.62)); f.accent2 = Math.random() < 0.4 ? [240, 236, 226] : rgb((h + any([150, 180, 210, 40])) % 360, 0.7, r(0.35, 0.75)); f.label = i(0, 7); f.words = "";
  f.contrast = i(88, 116); f.sat = clamp(f.sat + i(-18, 22), 30, 170); f.hueRot = f.hueRot.map((v) => clamp(v + i(-9, 9), -60, 60)); f.hueSat = f.hueSat.map((v) => clamp(v + i(-18, 18), 20, 190));
  const a = r(0, 6.28), s = r(0, 7), t = (x, k) => { const c = Math.cos(x) * k, d = Math.sin(x) * k; return [c, -c / 2 + 0.866 * d, -c / 2 - 0.866 * d].map(Math.round); }; f.splitSh = t(a, s); f.splitHi = t(a + 3.14 + r(-0.6, 0.6), s * 0.8);
  f.grain = clamp(Math.round(4 + Math.sqrt(iso) * r(0.5, 1.1)), 0, 90); f.grainSize = clamp(i(10, 24) + iso / 40, 8, 70); if (Math.random() < 0.3) { f.halation = [i(60, 190), i(200, 236), i(20, 32)]; f.halTint = any([[255, 60, 24], [255, 120, 40], [120, 160, 255], [255, 80, 140]]); }
  film = f; onShelf(-1); fresh(); swap();
};

/* ---------------------------------------------------------------- begin */

await boot();
await document.fonts.load('600 20px "Barlow Semi Condensed"');
makeShelf(); buttons();
let start = 0; const m = location.hash.match(/f=([\w-]+)/), had = stored("film");
try { if (m) film = fromLink(m[1]); else if (had) film = read(had); else start = 1; } catch { start = 1; }
if (start) film = read(shelf[0].text);
onShelf(shelf.findIndex((s) => write(s.film) === write(film)));
fields(); pages(); newLabel(true); mode(false);
layOut(); samples.forEach(thumbOf);
await show(samples[0]);
document.body.classList.add("ready");
const at = shelf.find((s) => s.button.classList.contains("on")); if (at) at.button.scrollIntoView({ inline: "center", block: "nearest" });
