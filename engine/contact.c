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

int fb_look(const fb_work *w, const fb_io *io, const fb_tables *t, const fb_opts *o, fb_raw *raw, int pw, int ph, uint8_t *out)
{
    typedef struct { uint32_t c[3], n; } cell;
    cell *cells = (cell *)(void *)w->part[FB_M_ROWS]; uint32_t *light = (uint32_t *)(void *)w->part[FB_M_MISC], *weight = light + 256, hist[64];
    uint32_t gr, gb, gain, lim, g[3], row, off; const uint8_t *p = w->part[FB_M_IN] + (io->fresh ? 0 : w->uncached); fb_job j;
    int rc, x, y, i, c, ev = o->ev, clip, sw, sh; uint16_t *to = (uint16_t *)(void *)(weight + 768);

    rc = fb_cr2_parse(io, w->part[FB_M_IN], w->uncached, raw);
    if (rc) return rc;
    sw = raw->small_w & ~1; sh = raw->small_h & ~1; row = (uint32_t)raw->small_w * 3;
    if (!raw->small_at || sw < pw || sh < ph || sw > 1024 || sh > 1024 || (uint32_t)(pw * ph) * sizeof(cell) > fb_need(FB_M_ROWS)) return FB_E_LAYOUT;
    fb_balance(raw, o, t, &gr, &gb);
    memset(cells, 0, (size_t)(pw * ph) * sizeof(cell)); memset(hist, 0, sizeof hist); memset(&j, 0, sizeof j);
    for (x = 0; x < 256; x++) {
        uint32_t l = light[x] = fb_small_light(x);
        for (c = 0; c < 3; c++) weight[c * 256 + x] = ((((l >> 2) * ((c == 0 ? gr : c == 1 ? 4096 : gb) >> 2)) >> 8) * (c == 0 ? 64u : c == 1 ? 166u : 26u)) >> 10;
    }
    for (x = 0; x < sw; x++) to[x] = (uint16_t)(x * pw / sw);

    /* the light in each place, and how bright the whole is, as meter_read() counts it */
    j.file = FB_FILE_RAW; j.buf = w->part[FB_M_IN];
    for (y = 0; y < sh; y += 2) {
        off = raw->small_at + (uint32_t)y * row;
        if (off < j.off || off + 2 * row > j.off + j.len) {
            j.off = off & ~511u; j.len = 4 * FB_CHUNK; j.got = 0;
            if (j.off + j.len > raw->small_at + (uint32_t)sh * row) j.len = raw->small_at + (uint32_t)sh * row - j.off;
            io->start(io->ctx, &j); io->finish(io->ctx, &j);
            if (io->fresh) io->fresh(io->ctx, j.buf, j.len);
            if (j.got != (int32_t)j.len) return FB_E_READ;
        }
        for (x = 0; x < sw; x += 2) {
            const uint8_t *a = p + (off - j.off) + x * 3; uint32_t s = 0;
            for (i = 0; i < 4; i++) {
                const uint8_t *q = a + (i & 1) * 3 + (uint32_t)(i >> 1) * row; cell *k = cells + (y + (i >> 1)) * ph / sh * pw + to[x + (i & 1)];
                k->c[0] += light[q[0]]; k->c[1] += light[q[1]]; k->c[2] += light[q[2]]; k->n++;
                s += weight[q[0]] + weight[256 + q[1]] + weight[512 + q[2]];
            }
            if (y >= 8 && y < sh - 8 && x >= 12 && x < sw - 12)
                hist[fb_e_of(s) >> 5] += x > sw / 4 && x < sw * 3 / 4 && y > sh / 4 && y < sh * 25 / 32 ? 2 : 1;
        }
    }
    if (o->auto_ev && sw == FB_GLOW_W && sh == FB_GLOW_H) ev += fb_meter(hist);
    gain = (uint32_t)(fb_exp2f((float)FB_CLAMP(ev, -300, 300) * 0.01f) * 4096.0f + 0.5f);
    lim = (uint32_t)(((uint64_t)FB_CLAMP(FB_MIN(gr, gb), 4096u, 8192u) * gain) >> 12);
    g[0] = (uint32_t)(((uint64_t)gr * gain) >> 12); g[1] = gain; g[2] = (uint32_t)(((uint64_t)gb * gain) >> 12);
    clip = fb_e_of(gain << 4) - 32;
    for (i = 0; i < pw * ph; i++, out += 3) {
        int e[3];
        for (c = 0; c < 3; c++) {
            uint32_t l = cells[i].n ? cells[i].c[c] / cells[i].n : 0, most = (c == 1 ? gain : lim) << 4;
            l = (uint32_t)(((uint64_t)l * g[c]) >> 12);
            e[c] = fb_e_of(FB_MIN(l, most));
        }
        color(t, clip, e[1], e[0], e[2], out);
    }
    return FB_OK;
}
