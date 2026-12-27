/* engine.js - the camera's engine, for the page and for its workers.
 *
 * Everything that happens to a picture happens in filmback.wasm: web/lab.c and
 * the camera's own code. This file moves pictures in and out of its memory.
 *
 * GPL-2.0-or-later. Part of Filmback. */

const enc = new TextEncoder(), dec = new TextDecoder();
export const PRINT_W = 4368, PRINT_H = 2912, SMALLEST = 1400;

/* How many dots of a print, 4368 x 2912 at most, go into one of these. */
export const bigness = (w, h) => Math.min(PRINT_W / Math.max(w, h), PRINT_H / Math.min(w, h));

export async function engine() {
  const { instance: { exports: core } } = await WebAssembly.instantiate(await (await fetch("filmback.wasm")).arrayBuffer(), {});
  const memory = () => new Uint8Array(core.memory.buffer);
  const put = (b) => { const at = core.lab_room(b.length + 1); memory().set(b, at); memory()[at + b.length] = 0; return at; };
  const cstr = (at) => { const m = memory(); let e = at; while (m[e]) e++; return dec.decode(m.subarray(at, e)); };
  const pixels = (at, w, h) => new ImageData(new Uint8ClampedArray(core.memory.buffer, at, w * h * 4).slice(), w, h);
  const textAt = core.lab_room(8192), dateAt = core.lab_room(32), errors = (n) => cstr(core.lab_error(n));

  let loaded = null, size = 0;
  const it = {
    core, memory, put, cstr, pixels, textAt,

    /* The film that everything after this is on. Returns its length. The
     * camera's shelf reads it at textAt. */
    film(text) {
      if (text === loaded) return size;
      const b = enc.encode(text).subarray(0, 8191); loaded = text; size = b.length;
      memory().set(b, textAt); memory()[textAt + b.length] = 0;
      const bad = core.lab_film(textAt, b.length);
      if (bad) console.warn("the recipe has a mistake in line", bad);
      return b.length;
    },

    label(text, w, h) {                 /* rolled out flat; changes the film */
      core.lab_clear(); it.film(text);
      const at = core.lab_room(w * h * 4); core.lab_label(at, w, h);
      return pixels(at, w, h);
    },

    /* o: { ev, wb, even, grain, glow, stamp, quality }, ev in 1/100 stop */
    settings(o) { core.lab_opts(Math.round(o.ev || 0), o.wb ? 1 : 0, o.even ? 1 : 0, o.grain === false ? 1 : 0, o.glow === false ? 1 : 0, o.stamp || 0); },

    /* A raw from a 5D to a finished JPEG, as the camera does it. */
    develop(raw, text, o, seed) {
      core.lab_clear(); it.film(text); it.settings(o);
      const room = 12e6, rAt = put(raw), pAt = core.lab_room(room), n = core.lab_develop(rAt, raw.length, pAt, room, o.quality || 92, seed);
      const out = n > 0 ? memory().slice(pAt, pAt + n) : null; core.lab_clear();
      if (!out) throw new Error(errors(-n));
      return out;
    },

    /* The same, small and at once, turned as the camera was held. */
    look(raw, text, o, side = 240) {
      core.lab_clear(); it.film(text); it.settings(o);
      const rAt = put(raw), at = core.lab_room(side * side * 4), bad = core.lab_look(rAt, raw.length, at, side), im = bad ? null : pixels(at, core.lab_looked_w(), core.lab_looked_h());
      core.lab_clear();
      if (bad) throw new Error(errors(bad));
      return im;
    },
    turned: () => core.lab_turned(),
    date: () => cstr(core.lab_date()),

    /* What the film does to a plain print at `at`, or to a part of one: lighter
     * or darker, the date, the glow, the film's colors, and grain on top.
     * v: { ev, x0, y0, big, all: [w, h] of the whole print, which } */
    expose(at, w, h, o, v) {
      const big = v.big, x0 = v.x0 || 0, y0 = v.y0 || 0, which = v.which || 0;
      if (v.ev) core.lab_lighter(at, w * h, Math.round(v.ev));
      if (v.light) { if (o.glow === false) v.light = false; else core.lab_light(at, w, h, big, which); }
      if (o.stamp && v.date) {
        const [a, b] = v.all, turned = v.turned || (b > a ? 6 : 1), side = turned === 6 || turned === 8;
        const d = memory(); d.fill(0, dateAt, dateAt + 32); d.set(enc.encode(v.date).subarray(0, 19), dateAt);
        core.lab_stamp(at, w, h, x0, y0, big, Math.round(side ? b : a), Math.round(side ? a : b), o.stamp, dateAt, turned);
      }
      if (o.glow !== false) core.lab_glow(at, w, h, x0, y0, big, which);
      core.lab_colors(at, at, w * h);
      if (o.grain !== false) core.lab_grain(at, w, h, Math.round(x0), Math.round(y0), big, v.seed || 1);
    },
  };
  core.lab_keep();
  return it;
}

/* The notes in a finished picture: when it was taken, and where they are, so
 * that its print can have them too. b: the start of the file. */
export function notes(b) {
  const d = new DataView(b.buffer, b.byteOffset, b.byteLength), out = { date: "", from: 0, to: 0 };
  try {
    if (d.getUint16(0) !== 0xFFD8) return out;
    for (let at = 2; at + 10 < b.length && b[at] === 0xFF; at += 2 + d.getUint16(at + 2)) {
      if (b[at + 1] === 0xDA) break;
      if (b[at + 1] !== 0xE1 || dec.decode(b.subarray(at + 4, at + 8)) !== "Exif") continue;
      const t = at + 10, le = b[t] === 0x49, u16 = (p) => d.getUint16(t + p, le), u32 = (p) => d.getUint32(t + p, le);
      out.from = at; out.to = at + 2 + d.getUint16(at + 2);
      const text = (p) => dec.decode(b.subarray(t + u32(p + 8), t + u32(p + 8) + 19));
      const each = (dir, fn) => { for (let i = 0, n = u16(dir); i < n; i++) fn(u16(dir + 2 + i * 12), dir + 2 + i * 12); };
      each(u32(4), (tag, p) => {
        if (tag === 0x112) out.turnAt = t + p + 8 - (le ? 0 : -1);
        if (tag === 0x132 && !out.date) out.date = text(p);
        if (tag === 0x8769) each(u32(p + 8), (g, q) => { if (g === 0x9003) out.date = text(q); });
      });
      break;
    }
  } catch { /* cut off, or not as it should be */ }
  if (!/^\d{4}:\d\d:\d\d/.test(out.date)) out.date = "";
  return out;
}
