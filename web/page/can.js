/* can.js - a film cartridge that turns, on a canvas.
 *
 * The label comes from the camera's own app/can.c, rolled out flat, so it is
 * the one on the camera's shelf. This wraps it around a cylinder with black
 * caps and lets the film hang out of its slot.
 *
 * GPL-2.0-or-later. Part of Filmback. */
import { write } from "./recipe.js";

/* f: a film. Returns a canvas that goes once around. */
export function labelOf(engine, f, wide = 1024) {
  const c = document.createElement("canvas"); c.width = wide; c.height = Math.round(wide * 0.47);
  c.getContext("2d").putImageData(engine.label(write(f), c.width, c.height), 0, 0);
  c.kind = f.kind;
  return c;
}

/* Black plastic and lacquer, around a cylinder with the light on the left. */
function black(g, x, w, k = 1) {
  const s = g.createLinearGradient(x, 0, x + w, 0);
  for (const [at, l] of [[0, 20], [0.05, 34], [0.13, 62], [0.2, 150], [0.245, 178], [0.29, 92], [0.38, 46], [0.55, 32], [0.74, 30], [0.86, 50], [0.93, 78], [0.97, 40], [1, 18]]) {
    const v = Math.round(l * k); s.addColorStop(at, `rgb(${v},${v},${Math.min(255, v + 3)})`);
  }
  return s;
}

/* h: all of it. turn: in full turns. out: how much film hangs out, in widths. */
export function drawCan(g, x, y, h, label, turn = 0, out = 0) {
  const w = h * 0.5, knob = h * 0.06, cap = h * 0.062, dip = h * 0.03, r = w / 2, cx = x + r, inset = w * 0.022;
  const top = y + knob, y0 = top + dip * 2 + cap, tall = h - knob - dip * 3 - cap * 2, line = Math.max(h / 320, 0.6);
  const lw = w - 2 * inset, lx = x + inset, lr = lw / 2, lip = w * 0.13;
  g.save();
  if (out > 0.02) film(g, x + w - inset + lip * 0.8, y0 + tall * 0.035, w * out, tall * 0.93, label.kind);

  /* the slot's lip: the label is folded around it, a little darker */
  g.save(); g.beginPath(); g.roundRect(x + w - inset * 2, y0 + dip * 0.5, lip, tall - dip * 0.2, [0, lip * 0.12, lip * 0.12, 0]); g.clip();
  const u0 = (((0.5 + 0.245 - turn) % 1) + 1) % 1;
  g.drawImage(label, u0 * (label.width - 2), 0, 1.5, label.height, x + w - inset * 2, y0 + dip * 0.5, lip, tall);
  let s = g.createLinearGradient(x + w - inset * 2, 0, x + w - inset * 2 + lip, 0);
  for (const [at, a] of [[0, 0.78], [0.22, 0.5], [0.5, 0.18], [0.75, 0.34], [1, 0.72]]) s.addColorStop(at, `rgba(6,5,8,${a})`);
  g.fillStyle = s; g.fillRect(x + w - inset * 2, y0, lip + 1, tall + dip); g.restore();

  /* the lower cap */
  g.fillStyle = black(g, x, w, 0.8);
  g.beginPath(); g.moveTo(x, y0 + tall - dip * 0.2); g.ellipse(cx, y0 + tall - dip * 0.2, r, dip, 0, Math.PI, 0, true); g.lineTo(x + w, y0 + tall + cap); g.ellipse(cx, y0 + tall + cap, r, dip, 0, 0, Math.PI); g.closePath(); g.fill();

  /* the label, a strip at a time */
  const px = g.getTransform().a || 1, stripes = Math.max(24, Math.ceil(lw * px)), sw = lw / stripes;
  for (let i = 0; i < stripes; i++) {
    const nx = ((i + 0.5) / stripes) * 2 - 1, a = Math.asin(nx) / (2 * Math.PI), sag = Math.sqrt(1 - nx * nx) * dip;
    const wide = Math.max(1, (label.width / (2 * Math.PI) / lr) * sw * 0.9);
    let u = (0.5 + a - turn) % 1; if (u < 0) u += 1;
    g.drawImage(label, Math.min(u * label.width, label.width - wide), 0, wide, label.height, lx + i * sw, y0 - dip + sag, sw + 0.6 / px, tall + dip);
  }
  /* how the light falls on it */
  const body = () => { g.beginPath(); g.moveTo(lx, y0 - dip); g.ellipse(cx, y0 - dip, lr, dip, 0, Math.PI, 0, true); g.lineTo(lx + lw, y0 + tall); g.ellipse(cx, y0 + tall, lr, dip, 0, 0, Math.PI); g.closePath(); };
  s = g.createLinearGradient(lx, 0, lx + lw, 0);
  for (const [at, a] of [[0, 0.6], [0.06, 0.32], [0.18, 0.04], [0.4, 0], [0.6, 0.12], [0.8, 0.42], [0.93, 0.68], [1, 0.8]]) s.addColorStop(at, `rgba(8,6,10,${a})`);
  body(); g.fillStyle = s; g.fill();
  s = g.createLinearGradient(lx, 0, lx + lw, 0);
  for (const [at, a] of [[0.13, 0], [0.2, 0.34], [0.245, 0.42], [0.3, 0.12], [0.4, 0], [0.88, 0], [0.94, 0.12], [0.98, 0]]) s.addColorStop(at, `rgba(255,253,248,${a})`);
  body(); g.fillStyle = s; g.fill();

  /* the upper cap, its lid, and the end of the spool */
  g.fillStyle = "rgba(0,0,0,.4)"; g.beginPath(); g.moveTo(lx, top + dip + cap); g.ellipse(cx, top + dip + cap + line * 1.6, lr, dip, 0, Math.PI, 0, true); g.closePath(); g.fill();
  g.fillStyle = black(g, x, w);
  g.beginPath(); g.moveTo(x, top + dip); g.lineTo(x, top + dip + cap); g.ellipse(cx, top + dip + cap, r, dip, 0, Math.PI, 0, true); g.lineTo(x + w, top + dip); g.closePath(); g.fill();
  s = g.createLinearGradient(x, top, x + w, top + dip * 2);
  s.addColorStop(0, "#5b5b60"); s.addColorStop(0.4, "#38383b"); s.addColorStop(1, "#1d1d1f");
  g.fillStyle = s; g.beginPath(); g.ellipse(cx, top + dip, r, dip, 0, 0, 7); g.fill();
  g.strokeStyle = "rgba(255,255,255,.26)"; g.lineWidth = line; g.beginPath(); g.ellipse(cx, top + dip, r - line / 2, dip - line / 2, 0, 0, Math.PI); g.stroke();
  const kr = r * 0.3;
  g.fillStyle = "rgba(0,0,0,.5)"; g.beginPath(); g.ellipse(cx + kr * 0.2, top + dip * 1.05, kr * 1.2, dip * 0.44, 0, 0, 7); g.fill();
  g.fillStyle = black(g, cx - kr, kr * 2, 1.1);
  g.beginPath(); g.moveTo(cx - kr, y + dip * 0.4); g.lineTo(cx - kr, top + dip * 0.9); g.ellipse(cx, top + dip * 0.9, kr, dip * 0.34, 0, Math.PI, 0, true); g.lineTo(cx + kr, y + dip * 0.4); g.closePath(); g.fill();
  g.fillStyle = "#55555a"; g.beginPath(); g.ellipse(cx, y + dip * 0.4, kr, dip * 0.34, 0, 0, 7); g.fill();
  /* the slit in it turns along */
  g.fillStyle = "#0c0c0d"; const c = Math.cos(turn * 2 * Math.PI);
  g.beginPath(); g.ellipse(cx, y + dip * 0.4, Math.max(kr * 0.7 * Math.abs(c), kr * 0.14), dip * (0.08 + 0.18 * (1 - Math.abs(c))), 0, 0, 7); g.fill();
  g.restore();
}

/* The loose end: brown on color negative film, gray on the others, then cut
 * to a tongue. */
function film(g, x, y, w, h, kind) {
  const cut = w * 0.56, low = h * 0.56, hole = h * 0.07, gap = h * 0.125;
  g.save();
  g.beginPath(); g.moveTo(x, y); g.lineTo(x + w - 6, y); g.quadraticCurveTo(x + w, y, x + w, y + 6); g.lineTo(x + w, y + low);
  g.lineTo(x + cut + h * 0.12, y + low); g.quadraticCurveTo(x + cut, y + low, x + cut, y + low + h * 0.12); g.lineTo(x + cut, y + h); g.lineTo(x, y + h); g.closePath(); g.clip();
  const s = g.createLinearGradient(x, y, x + w, y + h * 0.4), tones = kind === "BW" || kind === "SLIDE" ? ["#141416", "#3c3d42", "#6c6d74", "#2f3035", "#1b1b1e"] : ["#22120b", "#7a4022", "#b26a3c", "#6a361c", "#3a1c0f"];
  tones.forEach((t, i) => s.addColorStop([0, 0.28, 0.42, 0.58, 1][i], t));
  g.fillStyle = s; g.fillRect(x, y, w, h);
  g.fillStyle = "rgba(0,0,0,.35)"; g.fillRect(x, y, Math.min(w, h * 0.05), h);
  g.globalCompositeOperation = "destination-out";
  for (let i = x + w - gap; i > x - gap; i -= gap) for (const v of [y + h * 0.045, y + h - h * 0.045 - hole]) { g.beginPath(); g.roundRect(i, v, gap * 0.56, hole, hole * 0.28); g.fill(); }
  g.restore();
}
