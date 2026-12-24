/* controls.js - knobs, curves, a color wheel and pads. Each draws itself, works
 * with a mouse, a finger and the keyboard, and calls back while it moves.
 *
 * GPL-2.0-or-later. Part of Filmback. */

const clamp = (v, a, b) => Math.min(b, Math.max(a, v));
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; };

/* A canvas that is sharp on every screen. draw(g, w, h) in CSS dots. */
function sheet(cls, draw) {
  const c = el("canvas", cls);
  const paint = () => {
    const w = c.clientWidth, h = c.clientHeight, k = Math.min(window.devicePixelRatio || 1, 2);
    if (!w || !h) return;
    if (c.width !== Math.round(w * k) || c.height !== Math.round(h * k)) { c.width = Math.round(w * k); c.height = Math.round(h * k); }
    const g = c.getContext("2d");
    g.setTransform(k, 0, 0, k, 0, 0); g.clearRect(0, 0, w, h); draw(g, w, h);
  };
  new ResizeObserver(paint).observe(c);
  return [c, paint];
}

/* fn(x, y, first, event) in CSS dots while a pointer is down. */
function drag(c, fn, up) {
  const at = (e) => { const r = c.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; };
  c.addEventListener("pointerdown", (e) => { if (e.button) return; c.setPointerCapture(e.pointerId); fn(...at(e), true, e); });
  c.addEventListener("pointermove", (e) => { if (c.hasPointerCapture(e.pointerId)) fn(...at(e), false, e); });
  for (const n of ["pointerup", "pointercancel"]) c.addEventListener(n, () => up && up());
}

const accent = () => getComputedStyle(document.documentElement).getPropertyValue("--a").trim() || "#f2ac28";

/* ------------------------------------------------------------------ knob */

export function knob({ label, min, max, step = 1, home = 0, get, set, show = (v) => Math.round(v), small, title }) {
  const box = el("div", "knob" + (small ? " small" : "")), face = el("div", "face"), cap = el("div", "cap"), out = el("output"), name = el("span", "name", label);
  const ns = "http://www.w3.org/2000/svg", svg = document.createElementNS(ns, "svg");
  svg.setAttribute("viewBox", "-50 -50 100 100");
  const arc = (a, b, r) => { const p = (t) => [Math.sin(t) * r, -Math.cos(t) * r].map((x) => x.toFixed(2)); return `M${p(a)}A${r} ${r} 0 ${Math.abs(b - a) > Math.PI ? 1 : 0} ${b > a ? 1 : 0} ${p(b)}`; };
  const T = 2.36, track = document.createElementNS(ns, "path"), fill = document.createElementNS(ns, "path");
  track.setAttribute("d", arc(-T, T, 44)); track.setAttribute("class", "track"); fill.setAttribute("class", "fill");
  svg.append(track, fill); cap.append(el("i")); face.append(svg, cap); box.append(face, name, out);
  if (title) box.title = title;
  face.tabIndex = 0; face.setAttribute("role", "slider"); face.setAttribute("aria-label", label); face.setAttribute("aria-valuemin", min); face.setAttribute("aria-valuemax", max);
  const angle = (v) => -T + ((v - min) / (max - min)) * 2 * T;
  const draw = () => {
    const v = get(), a = angle(clamp(v, min, max)), z = angle(clamp(home, min, max));
    cap.style.transform = `rotate(${a}rad)`;
    fill.setAttribute("d", Math.abs(a - z) < 0.02 ? "" : arc(z, a, 44));
    out.textContent = show(v); face.setAttribute("aria-valuenow", v); face.setAttribute("aria-valuetext", show(v));
  };
  const put = (v) => { set(clamp(Math.round(v / step) * step, min, max)); draw(); };
  let from, v0;
  drag(face, (x, y, first, e) => { if (first) { from = [x, y]; v0 = get(); face.classList.add("held"); face.focus({ preventScroll: true }); return; } put(v0 + ((from[1] - y + (x - from[0]) * 0.6) / (e.shiftKey ? 900 : 190)) * (max - min)); }, () => face.classList.remove("held"));
  face.addEventListener("dblclick", () => put(home));
  face.addEventListener("wheel", (e) => { if (document.activeElement !== face) return; e.preventDefault(); put(get() - Math.sign(e.deltaY) * Math.max(step, (max - min) / 100)); }, { passive: false });
  face.addEventListener("keydown", (e) => {
    const k = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10 }[e.key];
    if (k) { e.preventDefault(); put(get() + k * step * (step < 1 ? 1 : Math.max(1, Math.round((max - min) / 100 / step)))); }
    else if (e.key === "Home" || e.key === "0") { e.preventDefault(); put(home); }
  });
  draw();
  return { el: box, draw };
}

/* --------------------------------------------------------------- the curve */

/* The same smooth line that the engine draws through the points. */
export function smooth(p, x) {
  const n = p.length;
  if (n < 2) return x;
  if (x <= p[0][0]) return p[0][1];
  if (x >= p[n - 1][0]) return p[n - 1][1];
  let k = 0; while (x > p[k + 1][0]) k++;
  const s = (i) => (p[i + 1][1] - p[i][1]) / (p[i + 1][0] - p[i][0]), h = p[k + 1][0] - p[k][0], d = s(k);
  const dl = k ? s(k - 1) : d, dr = k + 2 < n ? s(k + 1) : d;
  let m0 = dl * d <= 0 ? 0 : (dl + d) / 2, m1 = dr * d <= 0 ? 0 : (dr + d) / 2;
  if (!d) m0 = m1 = 0; else { const a = m0 / d, b = m1 / d, q = a * a + b * b; if (q > 9) { const t = 3 / Math.sqrt(q); m0 = t * a * d; m1 = t * b * d; } }
  const t = (x - p[k][0]) / h, dy = p[k + 1][1] - p[k][1];
  return p[k][1] + t * (h * m0 + t * (3 * dy - h * (2 * m0 + m1) + t * (h * (m0 + m1) - 2 * dy)));
}

export function curves({ get, set, histogram }) {
  const box = el("div", "curves"), tabs = el("div", "chips"), names = [["curve", "All"], ["curveR", "Red"], ["curveG", "Green"], ["curveB", "Blue"]];
  let which = "curve", held = -1;
  const color = { curve: "#f1efe9", curveR: "#ff5a4d", curveG: "#4cc26b", curveB: "#5b93ff" };
  const straight = () => [[0, 0], [255, 255]];
  const pts = (k = which) => { const p = get(k); return p.length > 1 ? p : straight(); };
  const pad = 12;
  const [c, paint] = sheet("plot", (g, w, h) => {
    const X = (v) => pad + (v / 255) * (w - 2 * pad), Y = (v) => h - pad - (v / 255) * (h - 2 * pad);
    const hist = histogram();
    if (hist) { g.fillStyle = "rgba(255,255,255,.07)"; g.beginPath(); g.moveTo(X(0), Y(0)); hist.forEach((v, i) => g.lineTo(X((i * 255) / (hist.length - 1)), Y(v * 200))); g.lineTo(X(255), Y(0)); g.fill(); }
    g.strokeStyle = "#2b2b2e"; g.lineWidth = 1;
    for (let i = 0; i <= 4; i++) { g.beginPath(); g.moveTo(X(i * 63.75), Y(0)); g.lineTo(X(i * 63.75), Y(255)); g.moveTo(X(0), Y(i * 63.75)); g.lineTo(X(255), Y(i * 63.75)); g.stroke(); }
    const line = (k, on) => {
      const p = pts(k); g.beginPath();
      for (let x = 0; x <= 255; x += 3) g.lineTo(X(x), Y(smooth(p, x)));
      g.strokeStyle = color[k]; g.globalAlpha = on ? 1 : 0.35; g.lineWidth = on ? 2.4 : 1.2; g.stroke(); g.globalAlpha = 1;
    };
    names.forEach(([k]) => { if (k !== which && get(k).length > 1) line(k, false); });
    line(which, true);
    pts().forEach(([x, y], i) => { g.beginPath(); g.arc(X(x), Y(y), i === held ? 8 : 5.5, 0, 7); g.fillStyle = i === held ? color[which] : "#111"; g.fill(); g.strokeStyle = color[which]; g.lineWidth = 2; g.stroke(); });
  });
  const inv = (x, y) => [clamp(((x - pad) / (c.clientWidth - 2 * pad)) * 255, 0, 255), clamp(((c.clientHeight - pad - y) / (c.clientHeight - 2 * pad)) * 255, 0, 255)];
  const near = (x, y) => { const [vx, vy] = inv(x, y); let best = -1, d0 = 18; pts().forEach((p, i) => { const d = Math.hypot(p[0] - vx, p[1] - vy); if (d < d0) { d0 = d; best = i; } }); return best; };
  drag(c, (x, y, first) => {
    let p = pts().map((q) => q.slice()); const [vx, vy] = inv(x, y);
    if (first) {
      held = near(x, y);
      if (held < 0) { if (p.length > 15) return; p.push([Math.round(vx), Math.round(vy)]); p.sort((a, b) => a[0] - b[0]); held = p.findIndex((q) => q[0] === Math.round(vx)); }
    } else if (held >= 0) {
      const lo = held ? p[held - 1][0] + 4 : 0, hi = held < p.length - 1 ? p[held + 1][0] - 4 : 255;
      if (held && held < p.length - 1 && (y < -26 || y > c.clientHeight + 26)) { p.splice(held, 1); held = -1; }     /* thrown out */
      else p[held] = [held === 0 || held === p.length - 1 ? p[held][0] : Math.round(clamp(vx, lo, hi)), Math.round(vy)];
    }
    set(which, p); paint();
  }, () => { held = -1; paint(); });
  c.addEventListener("dblclick", (e) => { const r = c.getBoundingClientRect(), i = near(e.clientX - r.left, e.clientY - r.top), p = pts().slice(); if (i > 0 && i < p.length - 1) { p.splice(i, 1); set(which, p); paint(); } });
  for (const [k, n] of names) {
    const b = el("button", "chip", n); b.type = "button"; b.style.setProperty("--c", color[k]);
    b.onclick = () => { which = k; draw(); }; tabs.append(b);
  }
  const reset = el("button", "chip quiet", "Straighten"); reset.type = "button"; reset.onclick = () => { set(which, []); draw(); }; tabs.append(reset);
  const draw = () => { [...tabs.children].forEach((b, i) => b.classList.toggle("on", names[i] && names[i][0] === which)); paint(); };
  box.append(tabs, c); draw();
  return { el: box, draw };
}

/* --------------------------------------------------------- the color wheel */

const hue = (h, s = 1, l = 0.5) => `hsl(${h} ${s * 100}% ${l * 100}%)`;
const names6 = ["Reds", "Yellows", "Greens", "Cyans", "Blues", "Magentas"];

/* Six handles: out is more of that color, around is another hue. */
export function wheel({ get, set, chosen }) {
  let at = 0, ring = null;
  const R = (w) => w / 2 - 6, place = (i, w) => { const { sat, rot } = get(i), a = ((i * 60 + rot) * Math.PI) / 180, r = (clamp(sat, 0, 200) / 200) * R(w) * 0.94; return [w / 2 + Math.sin(a) * r, w / 2 - Math.cos(a) * r]; };
  const [c, paint] = sheet("wheel", (g, w) => {
    const m = w / 2, r = R(w);
    if (!ring || ring.width !== Math.round(w * 2)) {
      ring = document.createElement("canvas"); ring.width = ring.height = Math.round(w * 2);
      const q = ring.getContext("2d"), im = q.createImageData(ring.width, ring.width), M = ring.width / 2;
      for (let y = 0, i = 0; y < ring.width; y++) for (let x = 0; x < ring.width; x++, i += 4) {
        const dx = x - M, dy = y - M, d = Math.hypot(dx, dy) / (r * 2); if (d > 1.01) continue;
        const h = ((Math.atan2(dx, -dy) / Math.PI) * 180 + 360) % 360, f = (n) => { const k = (n + h / 30) % 12; return 0.42 - 0.42 * d * 0.86 * Math.max(-1, Math.min(k - 3, 9 - k, 1)); };
        im.data[i] = f(0) * 255; im.data[i + 1] = f(8) * 255; im.data[i + 2] = f(4) * 255; im.data[i + 3] = d > 0.99 ? (1.01 - d) * 12750 : 255;
      }
      q.putImageData(im, 0, 0);
    }
    g.drawImage(ring, 0, 0, w, w);
    g.strokeStyle = "rgba(255,255,255,.28)"; g.setLineDash([3, 4]); g.beginPath(); g.arc(m, m, r * 0.47, 0, 7); g.stroke(); g.setLineDash([]);
    g.beginPath(); for (let i = 0; i < 6; i++) g.lineTo(...place(i, w)); g.closePath(); g.fillStyle = "rgba(255,255,255,.1)"; g.fill(); g.strokeStyle = "rgba(255,255,255,.65)"; g.lineWidth = 1.5; g.stroke();
    for (let i = 0; i < 6; i++) {
      const [x, y] = place(i, w), a = (i * 60 * Math.PI) / 180;
      g.strokeStyle = "rgba(255,255,255,.18)"; g.beginPath(); g.moveTo(m, m); g.lineTo(m + Math.sin(a) * r, m - Math.cos(a) * r); g.stroke();
      g.beginPath(); g.arc(x, y, i === at ? 11 : 8, 0, 7); g.fillStyle = hue(i * 60 + get(i).rot, 0.8, clamp(0.5 * (get(i).lum / 100), 0.15, 0.85)); g.fill(); g.strokeStyle = "#fff"; g.lineWidth = i === at ? 3 : 1.6; g.stroke();
    }
  });
  const pick = (i) => { at = i; chosen(i); paint(); };
  drag(c, (x, y, first) => {
    const w = c.clientWidth;
    if (first) { let best = 0, d0 = 1e9; for (let i = 0; i < 6; i++) { const [px, py] = place(i, w), d = Math.hypot(px - x, py - y); if (d < d0) { d0 = d; best = i; } } pick(best); if (d0 > 40) return; }
    const dx = x - w / 2, dy = y - w / 2;
    let rot = (Math.atan2(dx, -dy) * 180) / Math.PI - at * 60; rot = ((rot + 540) % 360) - 180;
    const sat = clamp((Math.hypot(dx, dy) / (R(w) * 0.94)) * 200, 0, 200);
    set(at, { sat: Math.abs(sat - 100) < 4 ? 100 : Math.round(sat), rot: Math.abs(rot) < 2.5 ? 0 : Math.round(clamp(rot, -60, 60)) }); paint();
  });
  c.tabIndex = 0; c.setAttribute("role", "application"); c.setAttribute("aria-label", "Color wheel. Tab chooses a color with 1 to 6, arrows change it.");
  c.addEventListener("keydown", (e) => {
    if (e.key >= "1" && e.key <= "6") { pick(e.key - 1); return; }
    const v = get(at), k = { ArrowUp: [4, 0], ArrowDown: [-4, 0], ArrowLeft: [0, -2], ArrowRight: [0, 2] }[e.key];
    if (k) { e.preventDefault(); set(at, { sat: clamp(v.sat + k[0], 0, 200), rot: clamp(v.rot + k[1], -60, 60) }); paint(); }
  });
  return { el: c, draw: paint, names: names6 };
}

/* ------------------------------------------------------------------ pads */

/* A tint: which way, and how far. v is red, green, blue; together nothing. */
export function tint({ label, get, set, max = 30 }) {
  const box = el("div", "tint"), out = el("span", "name", label);
  const pos = () => { const [r, g, b] = get(); return [(2 * r - g - b) / 3, (g - b) / Math.sqrt(3)]; };
  const [c, paint] = sheet("disk", (g, w) => {
    const m = w / 2, r = m - 3, s = g.createConicGradient(Math.PI / -2 + Math.PI / 2, m, m);
    for (let i = 0; i <= 12; i++) s.addColorStop(i / 12, hue(i * 30, 0.75, 0.5));
    g.beginPath(); g.arc(m, m, r, 0, 7); g.fillStyle = s; g.fill();
    const q = g.createRadialGradient(m, m, 0, m, m, r); q.addColorStop(0, "#5e5e60"); q.addColorStop(1, "rgba(94,94,96,0)"); g.fillStyle = q; g.fill();
    const [x, y] = pos(), px = m + (x / max) * r, py = m + (y / max) * r;
    g.strokeStyle = "rgba(255,255,255,.35)"; g.beginPath(); g.moveTo(m - 5, m); g.lineTo(m + 5, m); g.moveTo(m, m - 5); g.lineTo(m, m + 5); g.stroke();
    g.beginPath(); g.arc(px, py, 7, 0, 7); g.fillStyle = "#fff"; g.fill(); g.strokeStyle = "#111"; g.lineWidth = 2; g.stroke();
  });
  const go = (x, y) => { const d = Math.hypot(x, y); if (d > max) { x *= max / d; y *= max / d; } if (d < 1) x = y = 0; const h = Math.sqrt(3) / 2; set([x, -x / 2 + h * y, -x / 2 - h * y].map(Math.round)); paint(); };
  drag(c, (x, y) => { const m = c.clientWidth / 2; go(((x - m) / (m - 3)) * max, ((y - m) / (m - 3)) * max); });
  c.addEventListener("dblclick", () => go(0, 0));
  c.tabIndex = 0; c.setAttribute("aria-label", label + ": arrows move the tint");
  c.addEventListener("keydown", (e) => { const k = { ArrowUp: [0, -1], ArrowDown: [0, 1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] }[e.key]; if (k) { e.preventDefault(); const p = pos(); go(p[0] + k[0], p[1] + k[1]); } });
  box.append(c, out);
  return { el: box, draw: paint };
}

/* Two values at once: x across, y up. paint(g, w, h) draws what is behind. */
export function pad({ label, x, y, back, cls = "" }) {
  const box = el("div", "padbox " + cls), hint = el("span", "axis x", x.label), up = el("span", "axis y", y.label);
  const [c, paint] = sheet("pad", (g, w, h) => {
    back(g, w, h);
    const px = 10 + ((x.get() - x.min) / (x.max - x.min)) * (w - 20), py = h - 10 - ((y.get() - y.min) / (y.max - y.min)) * (h - 20);
    g.strokeStyle = "rgba(255,255,255,.22)"; g.lineWidth = 1; g.beginPath(); g.moveTo(px, 0); g.lineTo(px, h); g.moveTo(0, py); g.lineTo(w, py); g.stroke();
    g.beginPath(); g.arc(px, py, 9, 0, 7); g.fillStyle = accent(); g.fill(); g.strokeStyle = "#111"; g.lineWidth = 2.5; g.stroke();
  });
  const put = (vx, vy) => { x.set(Math.round(clamp(vx, x.min, x.max))); y.set(Math.round(clamp(vy, y.min, y.max))); paint(); };
  drag(c, (a, b) => put(x.min + ((a - 10) / (c.clientWidth - 20)) * (x.max - x.min), y.min + ((c.clientHeight - 10 - b) / (c.clientHeight - 20)) * (y.max - y.min)));
  c.tabIndex = 0; c.setAttribute("aria-label", `${label}: left and right change ${x.label.toLowerCase()}, up and down ${y.label.toLowerCase()}`);
  c.addEventListener("keydown", (e) => { const k = { ArrowUp: [0, 2], ArrowDown: [0, -2], ArrowLeft: [-2, 0], ArrowRight: [2, 0] }[e.key]; if (k) { e.preventDefault(); put(x.get() + k[0], y.get() + k[1]); } });
  box.append(c, up, hint);
  return { el: box, draw: paint };
}

export { el, sheet, drag, clamp };
