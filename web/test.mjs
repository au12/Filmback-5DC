/* Does the engine in the browser make the same prints as the camera's?
 *     node web/test.mjs print SITE PHOTO.CR2 FILM.FLM PRINT.JPG SEED [EV WB EVEN STAMP]
 *     node web/test.mjs page SITE PHOTO.CR2 PRINT.JPG
 * PRINT.JPG comes from fbdev, which the tests hold to the camera, dot for dot.
 * page: the parts of the page that need no browser.
 * GPL-2.0-or-later. Part of Filmback. */
import { readFileSync, readdirSync, writeFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { resolve } from "node:path";
const [, , what, site, raw, ...rest] = process.argv;
globalThis.fetch = async (f) => ({ arrayBuffer: async () => { const b = readFileSync(site + "/" + f.split("?")[0]); return b.buffer.slice(b.byteOffset, b.byteOffset + b.length); } });
globalThis.ImageData = class { constructor(data, width, height) { Object.assign(this, { data, width, height }); } };
const part = (n) => import(pathToFileURL(resolve(site, n)).href);
const { engine, notes } = await part("engine.js");
const e = await engine(), r = new Uint8Array(readFileSync(raw));
/* the picture: from the start-of-scan on. In front of it are the notes. */
const scan = (b) => Buffer.from(b).subarray(Buffer.from(b).lastIndexOf(Buffer.from([0xFF, 0xDA])));

if (what === "print") {
  const [film, print, seed, ev = 0, wb = 0, even = 0, stamp = 0] = rest, t = Date.now();
  const got = e.develop(r, readFileSync(film, "utf8"), { ev: +ev, wb: +wb, even: +even, stamp: +stamp }, +seed), want = readFileSync(print);
  const same = scan(got).equals(scan(want));
  console.log(same ? "the same" : "DIFFERENT", got.length, want.length, Date.now() - t + " ms");
  if (!same) writeFileSync("/tmp/web.jpg", got);
  process.exit(same ? 0 : 1);
}

let bad = 0; const check = (ok, name, more = "") => { if (!ok) { bad++; console.log("  FAILED:", name, more); } };
const { read, write, blank, toLink, fromLink } = await part("recipe.js"), { sift, zip } = await part("roll.js");

/* a film stays the film it is through the page, in a file and in a link */
const films = readdirSync(site + "/films").filter((f) => f.endsWith(".FLM"));
for (const f of films) {
  const text = readFileSync(`${site}/films/${f}`, "utf8"), film = read(text), a = Buffer.from(e.label(text, 256, 120).data), b = Buffer.from(e.label(write(film), 256, 120).data);
  check(a.equals(b), `${f}: the same cartridge after the page has read it`);
  check(write(read(write(film))) === write(film) && write(fromLink(toLink(film))) === write(film), `${f}: the same film from a link`);
  check(new Set(a).size > 3, `${f}: there is something on its label`);
}
check(read("NAME A\nWORDS b c\nACCENT3 1 2 3\n").words === "b c" && blank().accent3.length === 3, "the words on a label and its third color");
{ const text = "NAME A\nLAYERS 79 19 2 3 88 9 3 4 93\nMIX 110 -5 -5 0 100 0 0 0 100\n", film = read(text), again = read(write(film));
  check(film.layers.join() === "79,19,2,3,88,9,3,4,93" && again.layers.join() === film.layers.join() && again.mix.join() === film.mix.join() && !write(read("NAME A\n")).includes("LAYERS"), "what the film's layers see stays in the recipe", write(film));
  const line = (t) => { e.memory().set(new TextEncoder().encode(t), e.textAt); return e.core.lab_film(e.textAt, t.length); };
  check(line(text) === 0 && line("NAME A\nLAYERS 10 5 0 0 100 0 0 0 100\n") === 2, "a layer that sees nothing is a mistake"); }

/* the small picture: the plain one with the film on top is what the camera's
 * contact sheet shows; the page changes films that way */
const gold = readFileSync(site + "/films/GOLD200.FLM", "utf8"), small = e.look(r, "NAME Plain\n", {}), want = e.look(r, gold, {});
check(e.date() === "2026:12:22 23:14:00" && e.turned() === 1, "when a raw was taken", e.date());
e.film(gold); const W = small.width, H = small.height, at = e.core.lab_room(Math.max(W * H, 9600) * 4); e.memory().set(small.data, at); e.core.lab_colors(at, at, W * H);
const got = e.pixels(at, W, H).data; let off = 0; for (let i = 0; i < got.length; i++) off += Math.abs(got[i] - want.data[i]); off /= got.length;
check(off < 3, "the small pictures change films like the camera's", off);

/* lighter and darker, and the date */
const fill = (v) => e.memory().fill(v, at, at + 9600 * 4), mean = () => { const d = e.pixels(at, 120, 80).data; let s = 0; for (let i = 0; i < d.length; i += 4) s += d[i]; return s / 9600; };
fill(120); e.core.lab_lighter(at, 9600, 100); const up = mean(); fill(120); e.core.lab_lighter(at, 9600, -100); const down = mean();
check(up > 150 && down < 95, "lighter is lighter, darker is darker", [up, down]);
fill(up); e.core.lab_lighter(at, 9600, -100); check(Math.abs(mean() - 120) < 2.5, "and back again", mean());
fill(20); check(e.core.lab_meter(at, 120, 80) > 60, "a dark photo is evened out"); fill(118); check(Math.abs(e.core.lab_meter(at, 120, 80)) < 20, "a good one isn't", e.core.lab_meter(at, 120, 80));
const dated = (turned, w, h) => { const n = w * h, p = e.core.lab_room(n * 4), big = 4368 / Math.max(w, h); e.film(gold); e.memory().fill(16, p, p + n * 4); e.expose(p, w, h, { stamp: 1, grain: false, glow: false }, { big, all: [w * big, h * big], date: "1998:12:24 10:00:00", turned }); const d = e.pixels(p, w, h).data; let x = 0, y = 0, k = 0; for (let i = 0; i < n; i++) if (d[i * 4] > 110) { x += i % w; y += (i / w) | 0; k++; } return [x / k / w, y / k / h, k]; };
{ const [x, y, n] = dated(1, 624, 416); check(x > 0.75 && y > 0.85 && n > 100, "the date is at the bottom right", [x, y, n]); }
{ const [x, y, n] = dated(6, 416, 624); check(x < 0.15 && y > 0.75 && n > 100, "upright, it is where a film camera had it", [x, y, n]); }
{ const [x, y, n] = dated(8, 416, 624); check(x > 0.85 && y < 0.25 && n > 100, "and the other way up", [x, y, n]); }

/* the notes of a print: found again, so that another one can have them */
const n = notes(new Uint8Array(readFileSync(rest[0]))); check(n.date === "2026:12:22 23:14:00" && n.to > n.from && n.turnAt, "the date in a finished picture", JSON.stringify(n));
check(notes(new Uint8Array(50)).date === "" && notes(new Uint8Array(readFileSync(rest[0])).subarray(0, 60)).date === "", "a file that is cut off doesn't matter");

/* which files are photos */
const f = (at) => ({ name: at.split("/").pop(), at, type: "" });
const names = (l) => sift(l.map(f)).map((p) => p.name).join(" ");
check(names(["/DCIM/100EOS5D/IMG_0010.CR2", "/DCIM/100EOS5D/IMG_0002.CR2", "/DCIM/100EOS5D/IMG_0002.JPG", "/DCIM/100EOS5D/._IMG_0002.CR2", "/DCIM/ROLL0001/IMG_0002.JPG", "/FILMBACK/LOG1.TXT", "/DCIM/100EOS5D/IMG_0003.JPG"]) === "IMG_0002.CR2 IMG_0003.JPG IMG_0010.CR2", "a whole card: raws once, no prints, nothing else", names(["/DCIM/100EOS5D/IMG_0010.CR2"]));
check(names(["/Photos/IMG_0002.CR2", "/Photos/FB_0002.JPG", "/Photos/FB2_0002.JPG", "/Photos/_FB_0002.JPG", "/Photos/FB_0007.JPG"]) === "FB_0007.JPG IMG_0002.CR2", "prints copied beside their raws stay out");
check(sift([f("/DCIM/101EOS5D/IMG_0004.CR2")])[0].seed === 101 * 20000 + 8, "the camera's own grain for each photo");

/* the zip: other programs read it too, web.py sees to that */
const crc = (b) => { let c = -1; for (const v of b) { c ^= v; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xEDB88320 : c >>> 1; } return (c ^ -1) >>> 0; };
const files = ["one", "two and more"].map((t, i) => { const b = Buffer.from(t); return { name: `Gold 200/IMG_000${i}.JPG`, blob: new Blob([b]), crc: crc(b), size: b.length }; });
writeFileSync(site + "/../web.zip", Buffer.from(await zip(files).arrayBuffer()));
process.exit(bad ? 1 : 0);
