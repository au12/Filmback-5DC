/* Does the engine in the browser make the same print as the camera's?
 *     node web/test.mjs SITE PHOTO.CR2 FILM.FLM PRINT.JPG SEED
 * PRINT.JPG comes from fbdev, which the tests hold to the camera, dot for dot.
 * GPL-2.0-or-later. Part of Filmback. */
import { readFileSync, writeFileSync } from "node:fs";
const [, , site, raw, film, print, seed] = process.argv;
const { instance: { exports: e } } = await WebAssembly.instantiate(readFileSync(site + "/filmback.wasm"), {});
const put = (b) => { const at = e.lab_room(b.length + 1); new Uint8Array(e.memory.buffer).set(b, at); return at; };
const text = readFileSync(film), r = readFileSync(raw), room = 12e6;
let bad = e.lab_film(put(text), text.length);
if (bad) throw new Error("line " + bad);
const at = put(r), out = e.lab_room(room), t = Date.now();
const n = e.lab_develop(at, r.length, out, room, 92, Number(seed));
if (n < 0) throw new Error("error " + -n);
const got = Buffer.from(e.memory.buffer, out, n), want = readFileSync(print);
/* the picture: from the start-of-scan on. In front of it are the notes. */
const scan = (b) => b.subarray(b.lastIndexOf(Buffer.from([0xFF, 0xDA])));
const same = scan(got).equals(scan(want));
console.log(same ? "the same" : "DIFFERENT", n, want.length, Date.now() - t + " ms");
if (!same) writeFileSync("/tmp/web.jpg", got);
process.exit(same ? 0 : 1);
