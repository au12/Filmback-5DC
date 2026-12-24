/* can.js - a film cartridge that turns, on a canvas.
 *
 * The label is a flat picture that goes once around: 1024 across is a full
 * turn. Its designs are the ones in app/can.c, so the camera shows the same.
 *
 * GPL-2.0-or-later. Part of Filmback. */

const TW = 1024, TH = 512;

/* 0 the film's color, 1 its second, 2 white, 3 black. a: 256 is a quarter turn. */
function design(k, a, v) {
  let d;
  a = ((a + 512) & 1023) - 512;
  switch (k) {
    case 0: return v > 214 || v < 14 ? 1 : 0;
    case 1: return v > 150 ? 1 : v > 142 ? 2 : 0;
    case 2: d = a + ((v - 128) * 3) / 4; return d > 96 && d < 230 ? 1 : d > 236 && d < 252 ? 2 : 0;
    case 3: return a > 150 || a < -330 ? 1 : a > 138 ? 3 : 0;
    case 4: return v < 64 || v > 196 ? 1 : 0;
    case 5: d = v - 176; return d >= 0 && d < 60 && d % 20 < 11 ? 1 : 0;
    case 6: d = ((a + 210) * (a + 210)) / 3 + (v - 70) * (v - 70); return d < 2600 ? 1 : v > 226 ? 3 : 0;
    default: if (v < 192) return v < 10 ? 1 : 0; return v > 206 && v < 244 && (a & 63) > 12 ? 1 : 3;
  }
}

const bright = (c) => (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000;
const css = (c) => `rgb(${c.map(Math.round).join(",")})`;
const words = { NEGATIVE: "COLOR", SLIDE: "SLIDE", BW: "B&W", CINE: "CINE" };

export function labelOf(f, scale = 1) {
  const c = document.createElement("canvas"), w = (c.width = TW * scale), h = (c.height = TH * scale), g = c.getContext("2d");
  const im = g.createImageData(w, h), inks = [f.accent, f.accent2, [246, 244, 238], [18, 18, 19]];
  for (let y = 0, i = 0; y < h; y++) {
    const v = ((y + 0.5) * 256) / h;
    for (let x = 0; x < w; x++, i += 4) {
      const a = (x * 1024) / w - 512;
      let r = 0, gg = 0, b = 0;
      for (let s = 0; s < 4; s++) {               /* four looks a dot, so that edges are smooth */
        const q = inks[design(f.label, Math.round(a + (s & 1) * (512 / w)), v + (s >> 1) * (128 / h))];
        r += q[0]; gg += q[1]; b += q[2];
      }
      im.data[i] = r / 4; im.data[i + 1] = gg / 4; im.data[i + 2] = b / 4; im.data[i + 3] = 255;
    }
  }
  g.putImageData(im, 0, 0);
  const ink = bright(f.accent) > 110 ? "#141414" : "#fbfaf6", s = scale;
  const line = (t, x, y, size, weight, max) => {
    g.font = `${weight} ${size * s}px "Barlow Semi Condensed", sans-serif`;
    const k = Math.min(1, (max * s) / Math.max(g.measureText(t).width, 1));
    g.save(); g.translate(x * s, y * s); g.scale(k, k); g.fillText(t, 0, 0); g.restore();
  };
  g.fillStyle = ink; g.textAlign = "center"; g.textBaseline = "middle";
  const mid = f.label === 1 ? 118 : f.label === 6 ? 290 : 196;
  if (f.iso) line(String(f.iso), 512, mid, 150, 700, 330);
  if (words[f.kind]) line(words[f.kind], 512, mid + 88, 44, 600, 200);
  /* the back: the name, and the silver squares that tell a camera the speed */
  g.fillStyle = "#17171a"; g.fillRect(40 * s, 70 * s, 170 * s, 370 * s);
  const step = Math.round(Math.log2(Math.max(f.iso, 25) / 25) * 3), bits = [1, step & 1, step >> 1 & 1, step >> 2 & 1, step >> 3 & 1, 1, 1, 0, step & 1, 1, 0, 1];
  bits.forEach((on, i) => { g.fillStyle = on ? "#c9cbd0" : "#101012"; g.fillRect((50 + (i % 2) * 76) * s, (80 + (i >> 1) * 59) * s, 74 * s, 57 * s); });
  g.fillStyle = ink; g.save(); g.translate(300 * s, 256 * s); g.rotate(-Math.PI / 2);
  g.font = `600 ${40 * s}px "Barlow Semi Condensed", sans-serif`; g.fillText(f.name.toUpperCase().slice(0, 19), 0, 0); g.restore();
  g.save(); g.translate(820 * s, 256 * s); g.rotate(-Math.PI / 2);
  g.font = `600 ${40 * s}px "Barlow Semi Condensed", sans-serif`; g.fillText(f.name.toUpperCase().slice(0, 19), 0, 0); g.restore();
  return c;
}

function tin(g, x, w, dark = 0) {
  const s = g.createLinearGradient(x, 0, x + w, 0);
  for (const [at, l] of [[0, 34], [0.07, 92], [0.17, 226], [0.24, 250], [0.33, 196], [0.5, 138], [0.66, 106], [0.76, 162], [0.86, 140], [0.95, 62], [1, 26]]) {
    const v = Math.round(l * (1 - dark));
    s.addColorStop(at, `rgb(${v},${v},${Math.min(255, v + 4)})`);
  }
  return s;
}

/* h: all of it. turn: in full turns. out: how much film hangs out, in widths. */
export function drawCan(g, x, y, h, label, turn = 0, out = 0) {
  const w = h * 0.5, knob = h * 0.07, cap = h * 0.055, dip = h * 0.028, top = y + knob, r = w / 2, cx = x + r;
  const y0 = top + dip * 2 + cap, tall = h - knob - dip * 3 - cap * 2;
  g.save();
  if (out > 0.02) film(g, x + w + w * 0.03, y0 + tall * 0.05, w * out, tall * 0.9);
  /* the slot's lip */
  let s = g.createLinearGradient(x + w - 2, 0, x + w * 1.07, 0);
  s.addColorStop(0, "#2a2a2c"); s.addColorStop(0.5, "#5d5e62"); s.addColorStop(1, "#19191a");
  g.fillStyle = s; g.fillRect(x + w - w * 0.03, y0 + dip * 0.3, w * 0.1, tall - dip * 0.3);
  /* bottom cap */
  g.fillStyle = tin(g, x, w, 0.25);
  g.beginPath(); g.moveTo(x, y0 + tall); g.ellipse(cx, y0 + tall, r, dip, 0, Math.PI, 0, true); g.lineTo(x + w, y0 + tall + cap);
  g.ellipse(cx, y0 + tall + cap, r, dip, 0, 0, Math.PI); g.closePath(); g.fill();
  /* the label, a strip at a time */
  const px = g.getTransform().a || 1, stripes = Math.max(24, Math.ceil(w * px)), sw = w / stripes;
  for (let i = 0; i < stripes; i++) {
    const nx = ((i + 0.5) / stripes) * 2 - 1, a = Math.asin(nx) / (2 * Math.PI), sag = Math.sqrt(1 - nx * nx) * dip;
    let u = (0.5 + a - turn) % 1; if (u < 0) u += 1;
    g.drawImage(label, u * (label.width - 1), 0, 1, label.height, x + i * sw, y0 - dip + sag, sw + 0.6 / px, tall + dip);
  }
  /* how the light falls on it */
  const body = () => { g.beginPath(); g.moveTo(x, y0 - dip); g.ellipse(cx, y0 - dip, r, dip, 0, Math.PI, 0, true); g.lineTo(x + w, y0 + tall); g.ellipse(cx, y0 + tall, r, dip, 0, 0, Math.PI); g.closePath(); };
  s = g.createLinearGradient(x, 0, x + w, 0);
  for (const [at, a] of [[0, 0.62], [0.08, 0.3], [0.2, 0.02], [0.42, 0], [0.62, 0.16], [0.82, 0.5], [0.94, 0.76], [1, 0.86]]) s.addColorStop(at, `rgba(8,6,10,${a})`);
  body(); g.fillStyle = s; g.fill();
  s = g.createLinearGradient(x, 0, x + w, 0);
  for (const [at, a] of [[0.12, 0], [0.2, 0.62], [0.25, 0.68], [0.31, 0.16], [0.4, 0], [0.86, 0], [0.92, 0.14], [0.97, 0]]) s.addColorStop(at, `rgba(255,253,248,${a})`);
  body(); g.fillStyle = s; g.fill();
  /* top cap, lid, knob */
  g.fillStyle = tin(g, x, w);
  g.beginPath(); g.moveTo(x, top + dip); g.lineTo(x, top + dip + cap); g.ellipse(cx, top + dip + cap, r, dip, 0, Math.PI, 0, true); g.lineTo(x + w, top + dip); g.closePath(); g.fill();
  g.strokeStyle = "rgba(0,0,0,.55)"; g.lineWidth = Math.max(h / 340, 0.6);
  g.beginPath(); g.ellipse(cx, top + dip + cap, r, dip, 0, 0, Math.PI); g.stroke();
  s = g.createLinearGradient(x, top, x + w, top + dip * 2);
  s.addColorStop(0, "#d9dade"); s.addColorStop(0.45, "#9a9ba0"); s.addColorStop(1, "#54555a");
  g.fillStyle = s; g.beginPath(); g.ellipse(cx, top + dip, r, dip, 0, 0, 7); g.fill();
  const kr = r * 0.32;
  g.fillStyle = "rgba(0,0,0,.35)"; g.beginPath(); g.ellipse(cx + kr * 0.2, top + dip * 1.05, kr * 1.16, dip * 0.42, 0, 0, 7); g.fill();
  g.fillStyle = tin(g, cx - kr, kr * 2);
  g.beginPath(); g.moveTo(cx - kr, y + dip * 0.4); g.lineTo(cx - kr, top + dip * 0.9); g.ellipse(cx, top + dip * 0.9, kr, dip * 0.34, 0, Math.PI, 0, true); g.lineTo(cx + kr, y + dip * 0.4); g.closePath(); g.fill();
  g.fillStyle = "#c4c5ca"; g.beginPath(); g.ellipse(cx, y + dip * 0.4, kr, dip * 0.34, 0, 0, 7); g.fill();
  /* the slit in it turns along */
  g.fillStyle = "#2a2a2c"; const c = Math.cos(turn * 2 * Math.PI);
  g.beginPath(); g.ellipse(cx, y + dip * 0.4, Math.max(kr * 0.7 * Math.abs(c), kr * 0.14), dip * (0.08 + 0.18 * (1 - Math.abs(c))), 0, 0, 7); g.fill();
  g.restore();
}

function film(g, x, y, w, h) {
  const cut = w * 0.58, low = h * 0.56, hole = h * 0.075, gap = h * 0.128;
  g.save();
  g.beginPath(); g.moveTo(x, y); g.lineTo(x + w - 6, y); g.quadraticCurveTo(x + w, y, x + w, y + 6); g.lineTo(x + w, y + low);
  g.lineTo(x + cut + h * 0.12, y + low); g.quadraticCurveTo(x + cut, y + low, x + cut, y + low + h * 0.12); g.lineTo(x + cut, y + h); g.lineTo(x, y + h); g.closePath(); g.clip();
  const s = g.createLinearGradient(x, y, x + w, y + h * 0.4);
  s.addColorStop(0, "#1b1614"); s.addColorStop(0.3, "#4a3d37"); s.addColorStop(0.42, "#6d5b52"); s.addColorStop(0.56, "#3c312c"); s.addColorStop(1, "#231c1a");
  g.fillStyle = s; g.fillRect(x, y, w, h);
  g.globalCompositeOperation = "destination-out";
  for (let i = x + w - gap; i > x - gap; i -= gap) for (const v of [y + h * 0.045, y + h - h * 0.045 - hole]) { g.beginPath(); g.roundRect(i, v, gap * 0.58, hole, hole * 0.25); g.fill(); }
  g.restore();
}
