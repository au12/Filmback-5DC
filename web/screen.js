/* screen.js - the 5D's screen on the Film Lab's page: the shelf, drawn by the camera's own
 * shelf.c, can.c and draw.c, with a dial to turn.
 *
 * Every camera brings one of these. It fills an empty box, and gives back
 *     on(own)      the page shows it now; own: with the film on the bench in front
 *     off()        it doesn't any more
 *     film(text)   the film on the bench
 *     key(event)   a key was pressed while the page is at this camera: true if it took it
 *
 * GPL-2.0-or-later. Part of Filmback. */
const enc = new TextEncoder(), W = 720, H = 240;
const arrow = (d) => `<svg viewBox="0 0 24 24"><path d="${d}"/></svg>`;

/* more: { films(): [{ name, text }], save(prints), say(text) } */
export function camera(box, more) {
  box.classList.add("cam-5dc");
  box.innerHTML = `<div class="lcdbox"><canvas width="${W}" height="${H}" aria-label="The shelf on the 5D's screen, drawn by the camera's own code"></canvas></div>
    <div><p>This is the camera's own screen code, with your film on the shelf. Turn the dial.</p>
    <div class="dial"><button aria-label="Dial back">${arrow("m15 5-7 7 7 7")}</button><div class="ring"></div><button aria-label="Dial on">${arrow("m9 5 7 7-7 7")}</button></div></div>`;
  const pen = box.querySelector("canvas").getContext("2d"), ring = box.querySelector(".ring"), [back, next] = box.querySelectorAll(".dial button");
  let core = null, coming = null, text = "", shown = false, moving = false, turned = 0, lcdAt, textAt, mine, files;

  const load = async () => {
    const { instance } = await WebAssembly.instantiate(await (await fetch(new URL("engine.wasm", import.meta.url))).arrayBuffer(), { page: { now: () => performance.now(), rest() {} } });
    const c = instance.exports, put = (s) => { const b = enc.encode(s), at = c.lab_room(b.length + 1), m = new Uint8Array(c.memory.buffer); m.set(b, at); m[at + b.length] = 0; return { at, n: b.length }; };
    lcdAt = c.lab_room(W * H * 4); textAt = c.lab_room(8192); mine = put("YOURFILM.FLM").at;
    files = more.films().filter((f) => f.name.endsWith(".FLM")).map((f) => ({ name: put(f.name).at, ...put(f.text) }));
    c.lab_keep(); core = c;
  };
  function frame() {
    const again = core.shelf_draw(lcdAt);
    pen.putImageData(new ImageData(new Uint8ClampedArray(core.memory.buffer, lcdAt, W * H * 4).slice(), W, H), 0, 0);
    if (again && shown) setTimeout(frame, 55); else moving = false;
  }
  const move = () => { if (!moving) { moving = true; frame(); } };
  function fill() {
    if (!core || !shown || !text) return;
    const b = enc.encode(text).subarray(0, 8191), m = new Uint8Array(core.memory.buffer); m.set(b, textAt); m[textAt + b.length] = 0;
    core.shelf_empty(); core.shelf_put(mine, textAt, b.length);
    for (const f of files) core.shelf_put(f.name, f.at, f.n);
    core.shelf_open(mine); move();
  }
  const dial = (k) => { if (!core) return; core.shelf_key(k); turned += k === 2 ? 24 : -24; ring.style.setProperty("--r", turned + "deg"); move(); };
  back.onclick = () => dial(1); next.onclick = () => dial(2);
  let last = 0;
  box.addEventListener("wheel", (e) => { if (!e.target.closest(".dial")) return; e.preventDefault(); const t = performance.now(); if (t - last < 90) return; last = t; dial(e.deltaY > 0 ? 2 : 1); }, { passive: false });

  return {
    async on() { shown = true; await (coming ||= load().catch((e) => { coming = null; more.say("The 5D's screen can't be loaded just now."); throw e; })); fill(); },
    off() { shown = false; },
    film(t) { text = t; fill(); },
    key: () => false,
  };
}
