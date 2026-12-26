/* recipe.js - a film as an object, and as the text that goes on the card.
 * GPL-2.0-or-later. Part of Filmback. */

export const HUES = ["Reds", "Yellows", "Greens", "Cyans", "Blues", "Magentas"];
export const KINDS = { NEGATIVE: "Color negative", SLIDE: "Slide", BW: "Black and white", CINE: "Cinema" };

export const blank = () => ({
  name: "My film", maker: "Filmback", desc: "", iso: 400, kind: "NEGATIVE", wb: "AS_SHOT",
  accent: [242, 172, 40], accent2: [240, 236, 226], accent3: [206, 40, 40], label: 2, words: "",
  exposure: 0, contrast: 100, curve: [], curveR: [], curveG: [], curveB: [],
  layers: [100, 0, 0, 0, 100, 0, 0, 0, 100], mix: [100, 0, 0, 0, 100, 0, 0, 0, 100], fade: [41, 55], sat: 100,
  hueSat: [100, 100, 100, 100, 100, 100], hueRot: [0, 0, 0, 0, 0, 0], hueLum: [100, 100, 100, 100, 100, 100],
  splitSh: [0, 0, 0], splitHi: [0, 0, 0], bw: null,
  halation: [0, 232, 26], halTint: [255, 80, 40], grain: 0, grainSize: 30, sharp: 35,
});

const LISTS = {
  ACCENT: "accent", ACCENT2: "accent2", ACCENT3: "accent3", LAYERS: "layers", MIX: "mix", FADE: "fade", HUE_SAT: "hueSat", HUE_ROT: "hueRot", HUE_LUM: "hueLum",
  SPLIT_SH: "splitSh", SPLIT_HI: "splitHi", HALATION: "halation", HAL_TINT: "halTint",
};
const NUMBERS = { ISO: "iso", LABEL: "label", EXPOSURE: "exposure", CONTRAST: "contrast", SAT: "sat", GRAIN: "grain", GRAIN_SIZE: "grainSize", SHARP: "sharp" };
const CURVES = { CURVE: "curve", CURVE_R: "curveR", CURVE_G: "curveG", CURVE_B: "curveB" };

/* Filmback's .FLM and Soup Engine's .fs use the same words. */
export function read(text) {
  const r = blank();
  let raw = false;
  r.maker = "";
  for (const line of text.split(/\r?\n/)) {
    const m = line.replace(/#.*/, "").trim().match(/^(\S+)\s*(.*)$/);
    if (!m) continue;
    const key = m[1].toUpperCase(), rest = m[2].trim();
    if (key[0] === "[") { raw = key === "[RAW]"; continue; }
    if (raw) continue;
    const v = rest.split(/[\s,]+/).map(Number).filter((x) => !Number.isNaN(x));
    if (key === "NAME") r.name = rest;
    else if (key === "MAKER") r.maker = rest;
    else if (key === "DESC") r.desc = rest;
    else if (key === "WORDS") r.words = rest;
    else if (key === "KIND" && KINDS[rest.toUpperCase()]) r.kind = rest.toUpperCase();
    else if (key === "WB") r.wb = rest.toUpperCase();
    else if (key === "BW") { r.bw = v.length >= 3 ? v.slice(0, 3) : [30, 59, 11]; r.kind = "BW"; }
    else if (LISTS[key]) v.forEach((x, i) => { if (i < r[LISTS[key]].length) r[LISTS[key]][i] = x; });
    else if (key in NUMBERS && v.length) r[NUMBERS[key]] = v[0];
    else if (CURVES[key]) {
      const p = [];
      for (let i = 0; i + 1 < v.length; i += 2) p.push([v[i], v[i + 1]]);
      r[CURVES[key]] = p;
    }
  }
  if (r.kind === "BW" && !r.bw) r.bw = [30, 59, 11];
  return r;
}

const n = (x) => String(Math.round(x));
const list = (a) => a.map((x) => n(x).padStart(4)).join(" ");
const same = (a, b) => a.length === b.length && a.every((x, i) => Math.round(x) === Math.round(b[i]));
const plain = (s, max) => s.normalize("NFKD").replace(/[^\x20-\x7e]/g, "").replace(/#/g, "").trim().slice(0, max);

export function write(r, notes = true) {
  const d = blank(), out = [];
  const say = (k, v) => out.push(k.padEnd(11) + String(v).trim());
  if (notes) out.push("# Made with Filmback's Film Lab. Put it into FILMBACK/FILMS on the card.");
  say("NAME", plain(r.name, 19) || "My film");
  if (plain(r.maker, 19)) say("MAKER", plain(r.maker, 19));
  if (plain(r.desc, 55)) say("DESC", plain(r.desc, 55));
  if (r.iso) say("ISO", n(r.iso));
  say("KIND", r.kind);
  say("WB", r.wb);
  say("ACCENT", list(r.accent));
  say("ACCENT2", list(r.accent2));
  if (!same(r.accent3, d.accent3)) say("ACCENT3", list(r.accent3));
  say("LABEL", r.label);
  if (plain(r.words, 15)) say("WORDS", plain(r.words, 15));
  if (r.exposure) say("EXPOSURE", (Math.round(r.exposure * 100) / 100).toFixed(2));
  if (r.contrast !== 100) say("CONTRAST", n(r.contrast));
  if (r.kind === "BW") say("BW", list(r.bw));
  for (const [k, f] of Object.entries(CURVES)) if (r[f].length > 1) say(k, r[f].map((p) => `${n(p[0])} ${n(p[1])}`).join("  "));
  if (r.kind !== "BW") {
    for (const [k, f] of [["LAYERS", "layers"], ["MIX", "mix"]]) if (!same(r[f], d[f])) say(k, [0, 3, 6].map((i) => list(r[f].slice(i, i + 3))).join("  "));
    if (r.sat !== 100) say("SAT", n(r.sat));
    if (!same(r.hueSat, d.hueSat)) say("HUE_SAT", list(r.hueSat));
    if (!same(r.hueRot, d.hueRot)) say("HUE_ROT", list(r.hueRot));
    if (!same(r.hueLum, d.hueLum)) say("HUE_LUM", list(r.hueLum));
    if (!same(r.fade, d.fade)) say("FADE", list(r.fade));
  }
  if (!same(r.splitSh, d.splitSh)) say("SPLIT_SH", list(r.splitSh));
  if (!same(r.splitHi, d.splitHi)) say("SPLIT_HI", list(r.splitHi));
  if (r.halation[0] > 0) { say("HALATION", list(r.halation)); say("HAL_TINT", list(r.halTint)); }
  if (r.grain > 0) { say("GRAIN", n(r.grain)); say("GRAIN_SIZE", n(r.grainSize)); }
  say("SHARP", n(r.sharp));
  return out.join("\n") + "\n";
}

/* The camera's cards like eight letters and three. */
export const fileName = (r) => (plain(r.name, 40).toUpperCase().replace(/[^A-Z0-9]/g, "").slice(0, 8) || "MYFILM") + ".FLM";

/* A link that holds the whole film. */
export const toLink = (r) => btoa(write(r, false)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
export const fromLink = (s) => read(atob(s.replace(/-/g, "+").replace(/_/g, "/")));
