/*
 * contact.c - a small picture of a raw on a film, in a tenth of a second.
 *
 * For a contact sheet: the little picture that the camera puts into every raw
 * goes through the film's tables. As bright and in the same colors as the
 * print will be, but without its grain, glow or date.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

/* One color, as fb_tile_render_c works it out for four dots at once. */
static void color(const fb_tables *t, int clip, int g, int r, int b, uint8_t *out)
{
    int dr = r - g, db = b - g, m = 0, i, f[3], step[3], y, cb, cr; uint32_t eg, er, eb, cc = 0; int32_t cs = 0; const uint8_t *at;
    if (g >= clip && FB_MIN(dr, db) > 0) m = FB_MIN((FB_MIN(dr, db) * FB_MIN(g - clip, 32)) >> 5, 320);
    eg = t->axis_g[FB_MIN((g + m) >> 2, 1023)];
    er = t->axis_d[(dr - m) >> 2 & 1023]; eb = t->axis_d[(db - m) >> 2 & 1023];
    at = (const uint8_t *)t->node + ((eg + er + (eb & 0xFFFF) * FB_NODES) & 0xFFFF);
    f[0] = (int)(eg >> 16); f[1] = (int)(er >> 16); f[2] = (int)(eb >> 16);
    step[0] = (int)sizeof(fb_node) * FB_NODES * FB_NODES; step[1] = (int)sizeof(fb_node); step[2] = (int)sizeof(fb_node) * FB_NODES;
#define ORDER(a, b) if (f[b] > f[a]) { i = f[a]; f[a] = f[b]; f[b] = i; i = step[a]; step[a] = step[b]; step[b] = i; }
    ORDER(0, 1) ORDER(0, 2) ORDER(1, 2)
#undef ORDER
    for (i = 0; i < 4; i++) {
        const fb_node *k = (const fb_node *)(const void *)at; int part = (i ? f[i - 1] : 32) - (i < 3 ? f[i] : 0);
        cc += k->cc * (uint32_t)part; cs += k->s * part;
        if (i < 3) at += step[i];
    }
    y = (t->tone[FB_CLAMP(g + (cs >> 5) + m, 0, FB_TONE_N - 1)] + 1024 + 4) >> 3;
    cb = ((int32_t)(cc << 16) >> 24) + 128; cr = ((int32_t)cc >> 24) + 128;
    out[0] = (uint8_t)FB_CLAMP(y, 0, 255); out[1] = (uint8_t)FB_CLAMP(cb, 0, 255); out[2] = (uint8_t)FB_CLAMP(cr, 0, 255);
}

typedef struct { uint32_t c[3], n; } cell;
typedef struct {
    const fb_work *w; const fb_io *io; const fb_tables *t; const fb_raw *raw;
    int pw, ph, planar, keep; uint8_t *out;
    cell *cells;                        /* keep rows of places, one after the other */
    uint32_t *light, *weight, hist[64];
    uint16_t *to, *sum;                 /* which place each dot goes to; two rows' colors */
    int16_t *one;                       /* when each place is one dot: the working scale, right from the raw's byte */
    uint32_t gain, lim, g[3]; int clip;
} looks;

/* Light in the little picture to the working scale of the film's tables. */
static int scale(const looks *l, int c, uint32_t v)
{
    uint32_t most = (c == 1 ? l->gain : l->lim) << 4;
    v = (uint32_t)(((uint64_t)v * l->g[c]) >> 12);
    return fb_e_of(FB_MIN(v, most));
}

static void gains(looks *l, const fb_opts *o, uint32_t gr, uint32_t gb)
{
    int ev = o->ev, c, x;
    if (o->auto_ev && (l->raw->small_w & ~1) == FB_GLOW_W && (l->raw->small_h & ~1) == FB_GLOW_H) ev += fb_meter(l->hist);
    l->gain = (uint32_t)(fb_exp2f((float)FB_CLAMP(ev, -300, 300) * 0.01f) * 4096.0f + 0.5f);
    l->lim = (uint32_t)(((uint64_t)FB_CLAMP(FB_MIN(gr, gb), 4096u, 8192u) * l->gain) >> 12);
    l->g[0] = (uint32_t)(((uint64_t)gr * l->gain) >> 12); l->g[1] = l->gain; l->g[2] = (uint32_t)(((uint64_t)gb * l->gain) >> 12);
    l->clip = fb_e_of(l->gain << 4) - 32;
    if (l->one) for (c = 0; c < 3; c++) for (x = 0; x < 256; x++) l->one[x * 4 + c] = (int16_t)scale(l, c, l->light[x]);
}

/* A row of places is finished: light becomes colors, and it is empty again.
 * dots: where each place is one dot, they are looked up instead. */
static void look_row(looks *l, int y, const uint8_t *dots)
{
    int x, c, w = l->pw; cell *from = l->cells + y % l->keep * w;
    uint8_t rgb[3], *to = l->out + (l->planar ? y * w : y * w * 3), *cb = l->out + w * l->ph + (y >> 1) * (w / 2), *cr = cb + w * l->ph / 4;
    for (x = 0; x < w; x++) {
        int e[3];
        if (dots) { e[0] = l->one[dots[0] * 4]; e[1] = l->one[dots[1] * 4 + 1]; e[2] = l->one[dots[2] * 4 + 2]; dots += 3; }
        else for (c = 0; c < 3; c++) e[c] = scale(l, c, from[x].n ? from[x].c[c] / from[x].n : 0);
        color(l->t, l->clip, e[1], e[0], e[2], l->planar ? rgb : to + x * 3);
        if (l->planar) { to[x] = rgb[0]; l->sum[x & ~1] += rgb[1]; l->sum[x | 1] += rgb[2]; }
    }
    if (!dots) memset(from, 0, (size_t)w * sizeof *from);
    if (l->planar && y & 1) {
        for (x = 0; x < w; x += 2) { *cb++ = (uint8_t)((l->sum[x] + 2) >> 2); *cr++ = (uint8_t)((l->sum[x + 1] + 2) >> 2); }
        memset(l->sum, 0, (size_t)w * 2);
    }
}

/* Reads the little picture. count: how bright is the whole, as meter_read()
 * counts it; keep: the light in each place; draw: and each row as soon as it
 * is finished. */
static int look_read(looks *l, int count, int keep, int draw)
{
    const uint8_t *p = l->w->part[FB_M_IN] + (l->io->fresh ? 0 : l->w->uncached); const uint32_t *light = l->light, *weight = l->weight;
    int x, y, i, done = 0, sw = l->raw->small_w & ~1, sh = l->raw->small_h & ~1; uint32_t off, row = (uint32_t)l->raw->small_w * 3, at = l->raw->small_at; fb_job j;
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = l->w->part[FB_M_IN];
    for (y = 0; y < sh; y += 2) {
        off = at + (uint32_t)y * row;
        if (off < j.off || off + 2 * row > j.off + j.len) {
            j.off = off & ~511u; j.len = 4 * FB_CHUNK; j.got = 0;
            if (j.off + j.len > at + (uint32_t)sh * row) j.len = at + (uint32_t)sh * row - j.off;
            l->io->start(l->io->ctx, &j); l->io->finish(l->io->ctx, &j);
            if (l->io->fresh) l->io->fresh(l->io->ctx, j.buf, j.len);
            if (j.got != (int32_t)j.len) return FB_E_READ;
        }
        if (keep && !l->one) for (i = 0; i < 2; i++) {
            const uint8_t *q = p + (off - j.off) + (uint32_t)i * row; cell *k = l->cells + (y + i) * l->ph / sh % l->keep * l->pw;
            for (x = 0; x < sw; x++, q += 3) { cell *c = k + l->to[x]; c->c[0] += light[q[0]]; c->c[1] += light[q[1]]; c->c[2] += light[q[2]]; c->n++; }
        }
        if (count && y >= 8 && y < sh - 8) for (x = 12; x < sw - 12; x += 2) {
            const uint8_t *q = p + (off - j.off) + x * 3, *r = q + row;
            uint32_t s = weight[q[0]] + weight[256 + q[1]] + weight[512 + q[2]] + weight[q[3]] + weight[256 + q[4]] + weight[512 + q[5]]
                       + weight[r[0]] + weight[256 + r[1]] + weight[512 + r[2]] + weight[r[3]] + weight[256 + r[4]] + weight[512 + r[5]];
            l->hist[fb_e_of(s) >> 5] += x > sw / 4 && x < sw * 3 / 4 && y > sh / 4 && y < sh * 25 / 32 ? 2 : 1;
        }
        if (draw) for (; done < (y + 2) * l->ph / sh; done++) look_row(l, done, l->one ? p + (off - j.off) + (uint32_t)(done - y) * row : NULL);
    }
    return FB_OK;
}

int fb_look(const fb_work *w, const fb_io *io, const fb_tables *t, const fb_opts *o, fb_raw *raw, int pw, int ph, int planar, uint8_t *out)
{
    uint32_t gr, gb; int rc, x, y, c, sw; looks l;
    memset(&l, 0, sizeof l);
    l.w = w; l.io = io; l.t = t; l.raw = raw; l.pw = pw; l.ph = ph; l.planar = planar; l.out = out;
    l.cells = (cell *)(void *)w->part[FB_M_ROWS]; l.light = (uint32_t *)(void *)w->part[FB_M_MISC];
    l.weight = l.light + 256; l.to = (uint16_t *)(void *)(l.weight + 768); l.sum = l.to + 1024;

    rc = fb_cr2_parse(io, w->part[FB_M_IN], w->uncached, raw);
    if (rc) return rc;
    sw = raw->small_w & ~1;
    if (!raw->small_at || sw < pw || (raw->small_h & ~1) < ph || sw > 1024 || raw->small_h > 1025 || (planar && ((pw | ph) & 1))) return FB_E_LAYOUT;
    l.keep = (int)(fb_need(FB_M_ROWS) / ((uint32_t)pw * sizeof(cell)));
    if (l.keep < 4) return FB_E_LAYOUT;
    l.keep = FB_MIN(l.keep, ph);
    if (sw == pw && (raw->small_h & ~1) == ph) { l.one = (int16_t *)(void *)(l.sum + 1024); l.keep = 1; }
    fb_balance(raw, o, t, &gr, &gb);
    memset(l.cells, 0, (size_t)(pw * l.keep) * sizeof(cell)); memset(l.sum, 0, 1024 * 2);
    for (x = 0; x < 256; x++) {
        uint32_t v = l.light[x] = fb_small_light(x);
        for (c = 0; c < 3; c++) l.weight[c * 256 + x] = ((((v >> 2) * ((c == 0 ? gr : c == 1 ? 4096 : gb) >> 2)) >> 8) * (c == 0 ? 64u : c == 1 ? 166u : 26u)) >> 10;
    }
    for (x = 0; x < sw; x++) l.to[x] = (uint16_t)(x * pw / sw);

    if (l.keep == ph) {                 /* a small one: its light waits until the whole has been counted */
        if ((rc = look_read(&l, o->auto_ev, 1, 0)) != FB_OK) return rc;
        gains(&l, o, gr, gb);
        for (y = 0; y < ph; y++) look_row(&l, y, NULL);
        return FB_OK;
    }
    /* there isn't room for so much of a large one, so it may be read twice */
    if (o->auto_ev && (rc = look_read(&l, 1, 0, 0)) != FB_OK) return rc;
    gains(&l, o, gr, gb);
    return look_read(&l, 0, 1, 1);
}
