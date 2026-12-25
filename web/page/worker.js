/* worker.js - develops beside the page, so that the page stays quick. Several
 * of these share a roll.
 *
 * GPL-2.0-or-later. Part of Filmback. */
import { engine, notes, bigness, PRINT_W, PRINT_H, SMALLEST } from "./engine.js";

const ready = engine();
const bytes = async (f, n) => new Uint8Array(await (n ? f.slice(0, n) : f).arrayBuffer());

const table = new Uint32Array(256).map((_, i) => { for (let k = 0; k < 8; k++) i = i & 1 ? (i >>> 1) ^ 0xEDB88320 : i >>> 1; return i; });
const crc = (b) => { let c = -1; for (let i = 0; i < b.length; i++) c = table[(c ^ b[i]) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };

/* A plain print of a raw: the page puts films on it. */
async function plain(e, { file, text, o }) {
  const jpeg = e.develop(await bytes(file), text, { ...o, grain: false, glow: false, stamp: 0, quality: 95 }, 1);
  return { blob: new Blob([jpeg], { type: "image/jpeg" }), date: e.date(), turned: e.turned() };
}

/* A small plain one, for the contact sheet. */
async function look(e, { file, raw, text, o }) {
  if (raw) { const im = e.look(await bytes(file), text, o); return { im, date: e.date(), turned: e.turned() }; }
  const n = notes(await bytes(file, 131072)), all = await createImageBitmap(file), k = 240 / Math.max(all.width, all.height), w = Math.max(1, Math.round(all.width * k)), h = Math.max(1, Math.round(all.height * k));
  const g = new OffscreenCanvas(w, h).getContext("2d"); g.imageSmoothingQuality = "high"; g.drawImage(all, 0, 0, w, h); all.close();
  return { im: g.getImageData(0, 0, w, h), date: n.date, turned: 0 };
}

/* The print. A raw goes the camera's way, dot for dot. A finished picture gets
 * the film on top, a tile at a time, as large as it is. */
async function print(e, { file, raw, text, o, seed, date }) {
  if (raw) return done(e.develop(await bytes(file), text, o, seed));
  const all = await createImageBitmap(file), side = Math.max(all.width, all.height);
  const k = Math.min(bigness(all.width, all.height), Math.max(1, SMALLEST / side)), w = Math.round(all.width * k), h = Math.round(all.height * k), big = Math.max(1, bigness(w, h));
  const c = new OffscreenCanvas(w, h), g = c.getContext("2d", { willReadFrequently: true }), T = 1024; g.imageSmoothingQuality = "high"; g.drawImage(all, 0, 0, w, h);
  e.core.lab_clear(); e.film(text);
  const v = { big, all: [w * big, h * big], date, seed, ev: o.ev || 0 };
  /* a small one tells how bright it is, and where the light glows */
  const q = Math.min(1, SMALLEST / Math.max(w, h)), sw = Math.round(w * q), sh = Math.round(h * q), s = new OffscreenCanvas(sw, sh).getContext("2d", { willReadFrequently: true });
  s.imageSmoothingQuality = "high"; s.drawImage(all, 0, 0, sw, sh); all.close();
  const at = e.core.lab_room(Math.max(sw * sh, T * T) * 4);
  e.memory().set(s.getImageData(0, 0, sw, sh).data, at);
  if (o.even) v.ev += e.core.lab_meter(at, sw, sh);
  if (v.ev) e.core.lab_lighter(at, sw * sh, Math.round(v.ev));
  if (o.glow !== false) e.core.lab_light(at, sw, sh, big * w / sw, 0);
  for (let y = 0; y < h; y += T) for (let x = 0; x < w; x += T) {
    const tw = Math.min(T, w - x), th = Math.min(T, h - y);
    e.memory().set(g.getImageData(x, y, tw, th).data, at);
    e.expose(at, tw, th, o, { ...v, x0: x * big, y0: y * big });
    g.putImageData(e.pixels(at, tw, th), x, y);
  }
  e.core.lab_clear();
  let jpeg = await bytes(await c.convertToBlob({ type: "image/jpeg", quality: (o.quality || 92) / 100 }));
  const n = notes(await bytes(file, 131072));             /* when and with what it was taken */
  if (n.to) {
    const old = await bytes(file, n.to), keep = old.slice(n.from, n.to); if (n.turnAt) keep[n.turnAt - n.from] = 1;
    const both = new Uint8Array(jpeg.length + keep.length); both.set(jpeg.subarray(0, 2)); both.set(keep, 2); both.set(jpeg.subarray(2), 2 + keep.length); jpeg = both;
  }
  return done(jpeg);
}
const done = (b) => ({ blob: new Blob([b], { type: "image/jpeg" }), crc: crc(b), size: b.length });

const jobs = { plain, look, print };
onmessage = async ({ data }) => {
  try { postMessage({ id: data.id, out: await jobs[data.what](await ready, data) }); }
  catch (err) { postMessage({ id: data.id, error: (err && err.message) || "it can't be read" }); }
};
