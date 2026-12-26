/*
 * glow.c - the glow round bright lights.
 *
 * On real film it is called halation. Light that gets through the film's
 * layers goes on into the clear base below them. What hits the back of the
 * base at a steep angle leaves; what hits it at a flat one is thrown back
 * and exposes the film a second time, from behind. So the light comes back
 * in a ring: none of it closer than about twice the base's thickness, then
 * suddenly most of it, then less and less farther out. The layer for red is
 * the lowest one and gets the most. Film usually has a black coat on its
 * back that swallows this light. CineStill is cinema film without that coat.
 *
 * It is done here the way it happens: the light that comes back is added to
 * the light of the picture, before the film sees it. Everything else follows
 * from the film's own curves: that the glow is red far out and orange close
 * by, that it shows on black and not on white, that it levels off.
 *
 * Where the bright lights are is taken from the small picture inside the
 * raw. How bright they are isn't in the raw at all, since a lamp is far
 * beyond what the sensor can count. The smaller a clipped spot is, and the
 * darker everything around it, the more likely it is a lamp.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

enum { W = FB_GLOW_W, H = FB_GLOW_H, W2 = W / 2, H2 = H / 2, W4 = W / 4, H4 = H / 4,
       FAR = 10,                        /* the ring's reach, at most      */
       LAMPS = 3000 };

typedef struct { uint16_t x, y; uint32_t light; } lamp;

typedef struct {
    uint32_t near[H2 * W2], far[H4 * W4], wide[H4 * W4];
    uint16_t alone[H4 * W4];            /* would a light here be a lamp? 0..256 */
} room1;                                /* in the memory for raw rows     */
typedef struct {
    uint32_t row[2 * FAR + 1][W];
    uint16_t ring[FAR + 1][FAR + 1];
    uint32_t light[256], own[256];      /* of a cell, and what of it glows */
    lamp     lamp[LAMPS];
} room2;                                /* in the memory for clean data   */

_Static_assert(sizeof(room1) <= FB_RING_ROWS * FB_STRIDE * 2 && sizeof(room2) <= 2 * FB_CLEAN, "the glow needs more room");

/* Softens a picture by var, in 1/256ths of a square cell; adds passes until
 * it is done. */
static void soften(uint32_t *g, int w, int h, uint32_t var)
{
    int n = (int)(var / 120) + 1, x, y; uint32_t k1 = var / (uint32_t)(2 * n), k0 = 256 - 2 * k1;
    for (; n > 0; n--) {
        for (y = 0; y < h; y++) {
            uint32_t *p = g + y * w, a = p[0], b = p[0], c;
            for (x = 0; x < w; x++) { c = x + 1 < w ? p[x + 1] : b; p[x] = (k0 * b + k1 * (a + c)) >> 8; a = b; b = c; }
        }
        for (x = 0; x < w; x++) {
            uint32_t *p = g + x, a = p[0], b = p[0], c;
            for (y = 0; y < h; y++) { c = y + 1 < h ? p[w] : b; *p = (k0 * b + k1 * (a + c)) >> 8; a = b; b = c; p += w; }
        }
    }
}

/* The ring as weights for the cells around a light, 65536 altogether.
 * radius: its inner edge, in 1/16ths of a cell. */
static int ring_weights(uint16_t ring[FAR + 1][FAR + 1], int radius)
{
    /* Seen from the light, the base's back lies as far away as its thickness
     * and the way back is as long again: so (1 + (r / 2t)^2)^-2, where the
     * inner edge is at r = 1.83 t. From 2.4 times the inner edge on, the
     * soft pictures below take over. */
    int reach = FB_MIN((radius * 12 / 5 + 15) >> 4, FAR), i, j, a, b; float sum = 0, w[FAR + 1][FAR + 1], r2 = (float)(radius * radius);
    reach = FB_MAX(reach, 1);
    for (j = 0; j <= reach; j++) for (i = 0; i <= reach; i++) {
        w[j][i] = 0;
        for (b = -6; b <= 6; b += 4) for (a = -6; a <= 6; a += 4) {
            int x = i * 16 + a, y = j * 16 + b; float q = (float)(x * x + y * y) / r2, v = 1.0f + q * 0.84f;
            if (q > 5.8f) continue;
            v = 1.0f / (v * v) * (q > 2.9f ? (5.8f - q) * (1.0f / 2.9f) : 1.0f);
            w[j][i] += q < 0.8f ? v * 0.12f : q < 1.2f ? v * (0.12f + (q - 0.8f) * 2.2f) : v;
        }
        sum += w[j][i] * (float)((i ? 2 : 1) * (j ? 2 : 1));
    }
    for (j = 0; j <= FAR; j++) for (i = 0; i <= FAR; i++) ring[j][i] = i > reach || j > reach ? 0 : (uint16_t)(w[j][i] * 65535.0f / sum);
    return reach;
}

/* What a byte of the map says: the light in a cell on the working scale / 8,
 * and from 224 on also that the sensor could not hold the red in it. */
#define LEVEL(m) ((m) < 224 ? (m) : ((m) - 224) * 8 + 4)

/* map comes in as the picture's light, FB_GLOW_W x FB_GLOW_H, each byte made
 * by fb_glow_cell(). It goes out as the light that comes back: 0 for none,
 * else see fb_glow_line(). gain: the picture's brightness in 1/4096ths. rows,
 * clean: memory to work in, FB_M_ROWS and two times FB_CLEAN bytes. Returns 0
 * if nothing glows. */
int fb_glow_make(const fb_tables *t, uint8_t *map, uint32_t gain, void *rows, void *clean)
{
    room1 *a = rows; room2 *b = clean; int x, y, i, j, n, nlamps = 0, any = 0, reach, radius = t->hal_radius;
    uint32_t v;

    for (i = 0; i < 256; i++) {
        float l = (fb_exp2f((float)(LEVEL(i) * 8 + 4 - FB_E_ZERO) * (1.0f / FB_E_STOP)) - 1.0f) * (65536.0f / FB_E_KNEE);
        v = l > 0 ? (((uint32_t)l >> 4) * (gain >> 4)) >> 12 : 0;           /* 256: green clips */
        b->light[i] = v; b->own[i] = v > (uint32_t)t->hal_from ? v - (uint32_t)t->hal_from : 0;
    }

    /* ---- how bright are the lights that the sensor could not hold? A lamp
     * is a hundred times brighter, a window or a sky a few times. A lamp has
     * the dark around it, within some 15 cells, and hardly anything else in
     * there that is as bright. */
    memset(a->far, 0, sizeof a->far); memset(a->wide, 0, sizeof a->wide);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        int m = map[y * W + x], at = (y >> 2) * W4 + (x >> 2);
        a->far[at] += (uint32_t)LEVEL(m) * 128;
        if (LEVEL(m) >= 156) a->wide[at] += 4096;
    }
    soften(a->far, W4, H4, 1700); soften(a->wide, W4, H4, 600);
    for (i = 0; i < W4 * H4; i++) {
        /* the most light around it or beside it: or the corners of a window would be lamps */
        x = i % W4; y = i / W4; v = 0;
        for (j = FB_MAX(y - 1, 0); j <= FB_MIN(y + 1, H4 - 1); j++) for (n = FB_MAX(x - 1, 0); n <= FB_MIN(x + 1, W4 - 1); n++) v = FB_MAX(v, a->wide[j * W4 + n]);
        uint32_t dark = (uint32_t)FB_CLAMP(1499 - 451 - (int)(a->far[i] >> 8), 0, 410);     /* 2.2 to 4.2 stops below the sensor's limit */
        a->alone[i] = (uint16_t)(dark * 4546u / FB_MAX(v, 7281u));                           /* 256 up to a ninth of light, then less */
    }

    /* ---- the lights */
    memset(a->near, 0, sizeof a->near); memset(a->far, 0, sizeof a->far);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        const uint8_t *m = map + y * W + x; int e = LEVEL(*m), p = 0; uint32_t l = b->own[*m];
        if (*m >= 224) p = 256;
        else if (e > 126 && x > 1 && x < W - 2 && y > 1 && y < H - 2) {
            /* or a spot that doesn't fill its cell: two cells away it is dark */
            i = FB_MAX(FB_MAX(m[-2 * W - 2], m[-2 * W]), FB_MAX(m[-2 * W + 2], m[-2]));
            i = FB_MAX(i, FB_MAX(FB_MAX(m[2 * W - 2], m[2 * W]), FB_MAX(m[2 * W + 2], m[2])));
            p = FB_CLAMP(FB_MIN(e - i - 31, e - 126), 0, 25) * 10;
        }
        if (!p && !l) continue;
        p = (p * a->alone[(y >> 2) * W4 + (x >> 2)]) >> 8;
        l = FB_MIN((b->light[*m] * (256 + (uint32_t)p * 118)) >> 8, 65535u);        /* a lamp: 118 times what the sensor could hold */
        if (l <= (uint32_t)t->hal_from) continue;
        l -= (uint32_t)t->hal_from;
        any = 1;
        a->far[(y >> 2) * W4 + (x >> 2)] += l;                      /* sixteen to a cell */
        l = (l * 179) >> 8;
        if (p && nlamps < LAMPS) {
            lamp *q = &b->lamp[nlamps++];
            q->x = (uint16_t)x; q->y = (uint16_t)y; q->light = (l * (uint32_t)p) >> 8;
            l -= q->light;
        }
        a->near[(y >> 1) * W2 + (x >> 1)] += l * 4;                 /* four to a cell */
    }
    if (!any) return 0;

    /* ---- the soft part: near by for everything large, far out for all of it.
     *      radius is in 1/16ths of a fine cell, and so is each number of cells */
    v = (uint32_t)(radius * radius);
    soften(a->near, W2, H2, v * 28 / 100);                          /* 1.05 times the radius */
    soften(a->far, W4, H4, v * 23 / 100);                           /* 1.9 times */
    memcpy(a->wide, a->far, sizeof a->far);
    soften(a->wide, W4, H4, v * 61 / 100);                          /* 3.7 times */
    for (y = 0; y < H2; y++) for (x = 0; x < W2; x++) {
        int x0 = x >> 1, y0 = y >> 1, x1 = FB_CLAMP(x0 + (x & 1 ? 1 : -1), 0, W4 - 1), y1 = FB_CLAMP(y0 + (y & 1 ? 1 : -1), 0, H4 - 1);
        const uint32_t *f = a->far, *w = a->wide;
#define MIX(p) ((p[y0 * W4 + x0] * 9 + (p[y0 * W4 + x1] + p[y1 * W4 + x0]) * 3 + p[y1 * W4 + x1]) >> 4)
        a->near[y * W2 + x] += (MIX(f) * 64 + MIX(w) * 13) >> 8;
#undef MIX
    }

    /* ---- the rings round the lamps, and all of it as stops */
    reach = ring_weights(b->ring, radius);
    memset(b->row, 0, sizeof b->row);
    for (n = 0, y = -reach; y < H; y++) {
        uint32_t *row; const uint32_t *up, *down; uint8_t *out;
        for (; n < nlamps && b->lamp[n].y == y + reach; n++) {
            const lamp *q = &b->lamp[n]; int lo = FB_MAX(-reach, -(int)q->x), hi = FB_MIN(reach, W - 1 - (int)q->x);
            for (j = -reach; j <= reach; j++) {
                const uint16_t *k = b->ring[j < 0 ? -j : j]; int at = q->y + j;
                if (at < 0 || at >= H) continue;
                row = b->row[at % (2 * reach + 1)] + q->x;
                for (i = lo; i <= hi; i++) row[i] += (q->light * k[i < 0 ? -i : i]) >> 12;
            }
        }
        if (y < 0) continue;
        row = b->row[y % (2 * reach + 1)]; out = map + y * W;
        up = a->near + (y >> 1) * W2; down = a->near + FB_CLAMP((y >> 1) + (y & 1 ? 1 : -1), 0, H2 - 1) * W2;
        for (x = 0; x < W; x++) {
            int x0 = x >> 1, x1 = FB_CLAMP(x0 + (x & 1 ? 1 : -1), 0, W2 - 1), e;
            v = row[x] + ((up[x0] * 9 + (up[x1] + down[x0]) * 3 + down[x1]) >> 4);
            row[x] = 0;
            /* only what is more than its own light: inside a bright area as much comes back
             * as goes away, and the film's speed has that in it already */
            v -= FB_MIN(v, b->own[out[x]] * 16);
            e = v ? fb_stops(v) + t->hal_gain + FB_GLOW_NONE : 0;
            out[x] = (uint8_t)FB_CLAMP(e / FB_GLOW_STEP, 0, 255);
        }
    }
    return 1;
}

/* A byte of the map. light: of the cell, 65536 where green clips. full: its red
 * is more than the sensor can hold. */
uint8_t fb_glow_cell(uint32_t light, int full)
{
    int e = fb_e_of(light) >> 3;
    return (uint8_t)(full ? 224 + (e >> 3) : FB_MIN(e, 223));
}

/* Every 8 dots across the print, from 14 dots left of it: which column of the
 * map that is, and how far towards the next one in 1/256ths. cols: the print's
 * width in pieces of 16. */
void fb_glow_cross(uint32_t *cross, int cols)
{
    int x;
    for (x = 0; x < cols * 2 + 3; x++) cross[x] = (uint32_t)FB_CLAMP((x * 8 - 14) * W * 16 / cols - 128, 0, (W - 1) * 256 - 1);
}

/* The glow along a line across the print at those places, on the working scale
 * less FB_E_ZERO. y: which line, in dots; every 8, and two farther down. rows:
 * the print's height in pieces. Returns whether there is any. */
int fb_glow_line(const uint8_t *map, int16_t *out, const uint32_t *cross, int cols, int y, int rows)
{
    int fy = FB_CLAMP(y * H * 16 / rows - 128, 0, (H - 1) * 256 - 1), x; uint32_t any = 0;
    const uint8_t *p = map + (fy >> 8) * W; const uint32_t down = (uint32_t)fy & 255, up = 256 - down;
    for (x = 0; x < cols * 2 + 3; x++) {
        const uint8_t *a = p + (cross[x] >> 8); uint32_t v = cross[x] & 255;
        v = (a[0] * up + a[W] * down) * (256 - v) + (a[1] * up + a[W + 1] * down) * v;
        any |= v;
        out[x] = (int16_t)((int)(v * FB_GLOW_STEP >> 16) - FB_GLOW_NONE);
    }
    return any > 0;
}

/* Light on top of light, for everything that green has just made. How much
 * the glow adds to a sample on the working scale follows from how far it is
 * above it, or below.
 *
 * f: the glow at the left end of each of the four rows of groups; what comes
 * to it from one group to the next on the way to the middle; and from there on
 * to the right end. With green's share of it in there, and FB_LIT_LOW, and all
 * of it in the upper 16 bits. red, blue: their shares, less green's. add: what
 * is gained at each 8th step from FB_LIT_LOW below on up. */
void fb_tile_glow_c(fb_tile *t, const int32_t f[4][3], const int32_t rb[2], const int32_t *add)
{
    int x, y;
#define ADD(k) (uint32_t)((int32_t)(k) < 0 ? add[0] : add[(uint32_t)(k) >> 19])
    for (y = 0; y < 4; y++) {
        uint32_t *g = t->green + (y + 1) * 18 + 1, *c = t->chroma + (y + 1) * 10 + 1, at = (uint32_t)f[y][0];
        for (x = 0; x < 8; x++, g++, c++) {
            uint32_t u = g[0], v = g[9], rg = c[0], bg = c[11];
            uint32_t k0 = at - (u << 16), k1 = at - u, k2 = at - (v << 16), k3 = at - v;    /* of the group's four samples */
            uint32_t r = ADD(k0 - rg + (uint32_t)rb[0]), b = ADD(k3 - (bg << 16) + (uint32_t)rb[1]);
            k0 = ADD(k0); k3 = ADD(k3);
            g[0] = u + k0 + (ADD(k1) << 16);
            g[9] = v + ADD(k2) + (k3 << 16);
            c[0] = rg + ((r - k0) << 16);           /* red is the first of them */
            c[11] = (bg & 0xFFFF0000u) | ((bg + b - k3) & 0xFFFF);      /* and blue the last */
            at += (uint32_t)f[y][1 + (x >> 2)];
            if (x == 3) at += (uint32_t)((f[y][2] - f[y][1]) >> 1);     /* across the middle */
        }
    }
#undef ADD
}

/* Adds the glow to what green has made for this tile and the edges of the next
 * ones. a, b: its place in the lines above and below. */
FB_RENDER void fb_glow_tile(fb_tile *t, int half, const fb_tables *f, const int16_t *a, const int16_t *b)
{
    int most = FB_MAX(FB_MAX(FB_MAX(a[0], a[1]), a[2]), FB_MAX(FB_MAX(b[0], b[1]), b[2])), least = 4096, x, y; int32_t at[4][3], rb[2]; uint32_t *left = t->left[half];
    /* does it show at all? */
    if (most <= -900) return;
    for (y = 3; y < 10; y += 2) for (x = y & 2 ? 2 : 4; x < 9; x += 4) { int e = (int16_t)t->green[y * 9 + x]; least = FB_MIN(least, e); }
    if (most < least - 1294) return;
    for (y = 0; y < 4; y++) {
        int v = 2 * y + 1, l = a[0] * (8 - v) + b[0] * v, m = a[1] * (8 - v) + b[1] * v, r = a[2] * (8 - v) + b[2] * v;
        /* the middles of the groups lie 1, 3, 5, 7 eighths of the way */
        at[y][0] = (l * 8 + (m - l) + (f->hal_tint[1] + FB_E_ZERO + FB_LIT_LOW) * 64) * 1024;
        at[y][1] = 2 * (m - l) * 1024; at[y][2] = 2 * (r - m) * 1024;
    }
    rb[0] = (f->hal_tint[0] - f->hal_tint[1]) * 65536; rb[1] = (f->hal_tint[2] - f->hal_tint[1]) * 65536;
    fb_tile_glow(t, (const int32_t (*)[3])at, rb, f->lit);
    /* what green has put aside for the next tiles, again */
    memcpy(t->gline, t->green + 8 * 9 + 1, 32); memcpy(t->gline + 8, t->green + 9 * 9 + 1, 32);
    memcpy(t->cline, t->chroma + 4 * 10 + 1, 32); memcpy(t->cline + 8, t->chroma + 5 * 10 + 1, 32);
    for (y = 0; y < 10; y++) left[y] = t->green[y * 9 + 8];
    for (y = 0; y < 6; y++) { left[10 + 2 * y] = t->chroma[y * 10 + 8]; left[11 + 2 * y] = t->chroma[y * 10 + 9]; }
}
