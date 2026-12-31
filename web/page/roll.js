/* roll.js - many photos at once: finding them, sharing them out to the
 * workers, and one file to take the prints home in.
 *
 * GPL-2.0-or-later. Part of Filmback. */

/* ---- the workers */

const most = Math.max(1, Math.min(4, (navigator.hardwareConcurrency || 4) - 1));
const idle = [], waiting = [], asked = new Map();
let made = 0, count = 0;

function hire() {
  const w = new Worker("worker.js", { type: "module" }); made++;
  w.onmessage = ({ data }) => { const j = asked.get(data.id); asked.delete(data.id); idle.push(w); next(); data.error ? j.no(new Error(data.error)) : j.yes(data.out); };
  w.onerror = (e) => { for (const [id, j] of asked) if (j.w === w) { asked.delete(id); j.no(new Error(e.message || "it can't be read")); } made--; next(); };
  return w;
}
function next() {
  while (waiting.length && (idle.length || made < most)) {
    const j = waiting.shift(), w = idle.pop() || hire(), id = ++count;
    j.w = w; asked.set(id, j); w.postMessage({ ...j.data, what: j.what, id });
  }
}
/* what: plain, look or print. first: before the others that wait. */
export const work = (what, data, first) => new Promise((yes, no) => { waiting[first ? "unshift" : "push"]({ what, data, yes, no }); next(); });
/* Nobody needs these any more. */
export function forget(what) { for (let i = waiting.length; i--;) if (waiting[i].what === what) waiting.splice(i, 1)[0].no(new Error("stopped")); }

/* ---- finding photos */

const RAW = /\.cr2$/i, PICTURE = /\.(jpe?g|png|webp|avif|gif|bmp|heic|heif|tiff?)$/i, FILM = /\.(flm|fs)$/i;
export const isRaw = (n) => RAW.test(n), isFilm = (n) => FILM.test(n);

/* What was dropped, with everything inside of folders. */
export async function gather(items) {
  const out = [], entries = [...items].map((i) => i.webkitGetAsEntry && i.webkitGetAsEntry()).filter(Boolean);
  const walk = async (e) => {
    if (e.isFile) { const f = await new Promise((y) => e.file(y, () => y(null))); if (f) { f.at = e.fullPath; out.push(f); } return; }
    const r = e.createReader();
    for (;;) { const some = await new Promise((y) => r.readEntries(y, () => y([]))); if (!some.length) break; for (const s of some) await walk(s); }
  };
  for (const e of entries) await walk(e);
  return out;
}

/* Which of these are photos, in the order they were taken. A raw that has a
 * finished picture beside it counts once. Prints of the camera stay out, also when
 * they lie in one folder with their raws: FB_0042.JPG, FB2_0042.JPG, 101F0042.JPG. */
export function sift(files) {
  const path = (f) => f.at || f.webkitRelativePath || f.name, many = files.length > 1;
  const good = [...files].filter((f) => (RAW.test(f.name) || PICTURE.test(f.name) || /^image\//.test(f.type)) && f.name[0] !== "." && !(many && /(^|\/)ROLL\d{4}\//i.test(path(f))));
  const raws = new Set(good.filter((f) => RAW.test(f.name)).map((f) => path(f).replace(RAW, "").toUpperCase()));
  const spot = (f) => path(f).replace(/[^/]*$/, "").toUpperCase() + (f.name.match(/(\d{4})\.[^.]+$/) || [])[1], spots = new Set(good.filter((f) => RAW.test(f.name)).map(spot));
  const print = (f) => /^(FB[2-9A-Z]?_|_F[2-9A-Z]_|\d{3}[F-Z])\d{4}\.JPG$/i.test(f.name) && spots.has(spot(f));
  return good.filter((f) => RAW.test(f.name) || !print(f) && !raws.has(path(f).replace(/\.[^.]+$/, "").toUpperCase()))
    .sort((a, b) => path(a).localeCompare(path(b), "en", { numeric: true }))
    .map((f) => ({ file: f, name: f.name, raw: RAW.test(f.name), seed: seedOf(f.name, path(f)) }));
}

/* Its own grain, and the same that the camera gives it. */
function seedOf(name, path) {
  const m = name.match(/^(IMG_|_MG_)(\d{4})\.CR2$/i), d = path.match(/(?:^|\/)(\d{3})[A-Z0-9_]{5}\//i);
  if (m) return (d ? +d[1] : 100) * 20000 + m[2] * 2 + (m[1][0] === "_" ? 1 : 0);
  let h = 7; for (const c of name) h = (h * 31 + c.charCodeAt(0)) >>> 0;
  return h % 19980000 + 1;
}

/* ---- one file with all of them in it. files: { name, blob, crc, size }. The
 * prints are packed already, so they only go one after the other. */
export function zip(files) {
  const enc = new TextEncoder(), parts = [], list = [], d = new Date();
  const day = ((d.getFullYear() - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate(), time = (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1);
  let at = 0;
  const head = (sign, f, n, central) => {
    const b = new DataView(new ArrayBuffer(central ? 46 : 30)); let p = 0; const w = (v, k) => { k === 2 ? b.setUint16(p, v, true) : b.setUint32(p, v, true); p += k; };
    w(sign, 4); if (central) w(20, 2); w(20, 2); w(0x800, 2); w(0, 2); w(time, 2); w(day, 2); w(f.crc, 4); w(f.size, 4); w(f.size, 4); w(n.length, 2); w(0, 2);
    if (central) { w(0, 2); w(0, 2); w(0, 2); w(0, 4); w(f.at, 4); }
    return new Uint8Array(b.buffer);
  };
  for (const f of files) { const n = enc.encode(f.name); f.at = at; parts.push(head(0x04034B50, f, n), n, f.blob); at += 30 + n.length + f.size; }
  const start = at;
  for (const f of files) { const n = enc.encode(f.name); list.push(head(0x02014B50, f, n, true), n); at += 46 + n.length; }
  const e = new DataView(new ArrayBuffer(22)); e.setUint32(0, 0x06054B50, true); e.setUint16(8, files.length, true); e.setUint16(10, files.length, true); e.setUint32(12, at - start, true); e.setUint32(16, start, true);
  return new Blob([...parts, ...list, new Uint8Array(e.buffer)], { type: "application/zip" });
}
