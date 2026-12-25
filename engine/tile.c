/*
 * tile.c - from raw samples to a finished 16 x 8 piece of the print.
 *
 * Each sensor pixel sees one color. This fills in green everywhere, looks
 * the color of each 2 x 2 group up in the film's table, and gives every
 * pixel its brightness through the film's tone table.
 *
 * It works on one small tile at a time so that everything it touches stays
 * in the processor's 4 KB cache. A tile needs a little of its neighbors:
 * green and color are made two pixels ahead to the right and below, and
 * the last rows and columns are kept for the next tile.
 *
 * Samples are handled two to a 32-bit word wherever that saves work. A word
 * (a << 16) + b behaves under + and - like two numbers side by side, as
 * long as neither outgrows its 16 bits; the halves only get in each other's
 * way in the last place, which nobody will ever see.
 *
 * These are the plain versions. arm/tile.S does the same sums faster, and
 * the tests hold the two to the same bits.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

#define S (FB_STRIDE / 2)               /* a row, in words */

static int32_t iabs(int32_t x) { return x < 0 ? -x : x; }

/* Green where the sensor has red or blue: along the direction in which the
 * picture changes least, corrected by how the pixel's own color bends
 * (Hamilton and Adams). Everything here is in 1/65536ths of a step.
 *   lh, lv  how much the pixel's own color bends across and down
 *   gh, gv  the difference between the greens on both sides
 *   sh, sv  twice their sum */
static int green(int32_t lh, int32_t lv, int32_t gh, int32_t gv, int32_t sh, int32_t sv, int32_t thr)
{
    int32_t d = iabs(gh) + iabs(lh) - iabs(gv) - iabs(lv), g;
    sh += lh; sv += lv;
    g = sh + sv;
    if (d > thr) g = sv * 2;
    if (d < -thr) g = sh * 2;
    return g >> 19;
}

/* raw: the sample at the tile's top left corner. Even rows are red and
 * green, odd rows green and blue. */
void fb_tile_green_c(fb_tile *t, const uint16_t *raw, int half)
{
    uint32_t *left = t->left[half]; int x, y, i;

    for (y = 0; y < 10; y++) t->green[y * 9] = left[y];
    for (y = 0; y < 6; y++) { t->chroma[y * 10] = left[10 + 2 * y]; t->chroma[y * 10 + 1] = left[11 + 2 * y]; }
    for (x = 1; x <= 8; x++) {
        t->green[x] = t->gline[x - 1];   t->green[9 + x] = t->gline[7 + x];
        t->chroma[x] = t->cline[x - 1];  t->chroma[10 + x] = t->cline[7 + x];
    }
    for (y = 1; y <= 4; y++) for (x = 1; x <= 8; x++) {
        const int32_t *w = (const int32_t *)(const void *)raw + 2 * y * S + x;
        uint32_t *g = t->green + 2 * y * 9 + x, *c = t->chroma + y * 10 + x;
        int gr, gb, dr, db;
#define LO(v) ((int32_t)((uint32_t)(v) << 16))
        /* w[0] is this row's red (low half) and green (high half) */
        gr = green(LO(w[0]) * 2 - LO(w[-1]) - LO(w[1]), LO(w[0]) * 2 - LO(w[-2 * S]) - LO(w[2 * S]),
                   w[-1] - w[0], LO(w[-S]) - LO(w[S]),
                   (w[-1] + w[0]) * 2, (LO(w[-S]) + LO(w[S])) * 2, t->dir_thr);
        /* w[S] is green (low half) and blue (high half) */
        gb = green(w[S] * 2 - w[S - 1] - w[S + 1], w[S] * 2 - w[-S] - w[3 * S],
                   LO(w[S]) - LO(w[S + 1]), w[0] - w[2 * S],
                   (LO(w[S]) + LO(w[S + 1])) * 2, (w[0] + w[2 * S]) * 2, t->dir_thr);
#undef LO
        dr = (w[0] & 0xFFFF) - gr;
        db = (w[S] >> 16) - gb;
        g[0] = (uint32_t)w[0] - (uint32_t)dr;
        g[9] = (uint32_t)w[S] - ((uint32_t)db << 16);
        /* red's difference in the high half; blue's in the low half one
         * place down and to the right, which is where render wants it */
        c[0] = (c[0] & 0xFFFF) | (uint32_t)dr << 16;
        c[11] = (c[11] & 0xFFFF0000u) | ((uint32_t)db & 0xFFFF);
    }
    for (i = 0; i < 8; i++) {
        t->gline[i] = t->green[8 * 9 + 1 + i];   t->gline[8 + i] = t->green[9 * 9 + 1 + i];
        t->cline[i] = t->chroma[4 * 10 + 1 + i]; t->cline[8 + i] = t->chroma[5 * 10 + 1 + i];
    }
    for (y = 0; y < 10; y++) left[y] = t->green[y * 9 + 8];
    for (y = 0; y < 6; y++) { left[10 + 2 * y] = t->chroma[y * 10 + 8]; left[11 + 2 * y] = t->chroma[y * 10 + 9]; }
}

#define G_STEP ((int)sizeof(fb_node) * FB_NODES * FB_NODES)
#define B_STEP ((int)sizeof(fb_node) * FB_NODES)
#define R_STEP ((int)sizeof(fb_node))

/* upper, lower: the tile's piece of the film's two layers of grain, four dots to
 * a word: the first, the third, the second, the fourth. The first layer's
 * rows run down from there, the second's up. The 128 that no grain at all
 * comes to in the end has been taken off t->tone. */
void fb_tile_render_c(fb_tile *t, const uint32_t *upper, const uint32_t *lower, const uint32_t *tint)
{
    int x, y, i;

    for (y = 0; y < 4; y++) for (x = 0; x < 8; x++) {
        const uint32_t *p = t->chroma + y * 10 + x, *g = t->green + y * 18 + x;
        const uint32_t *n1 = upper + 8 * y + (x >> 1), *n2 = lower - 8 * y + (x >> 1);
        uint32_t *o = (uint32_t *)(void *)t->y + 16 * y + x;
        uint32_t z, two, eg, er, eb, cc, w; int32_t cs, m = 0; int f[3], step[3];
        const uint8_t *at;

        /* Red minus green and blue minus green in the middle of the group
         * of four, from the four nearest: weights 9 3 3 1. */
        z = (p[1] + p[10]) * 3 + p[0] + p[11] + ((p[0] & 0xFFFF0000u) | (p[11] & 0xFFFF)) * 8 + tint[y * 16 + x];

        /* the group's two real greens, added up in the high half */
        two = g[0] + (g[9] << 16);
        eg = t->axis_g[two >> 19];
        er = t->axis_d[z >> 22];
        eb = t->axis_d[(z << 16) >> 22];

        /* Green has run out but red and blue both go on: take the smaller
         * of the two for how bright it really was. */
        if (two >= t->clip_two) {
            int dr = (int32_t)z >> 20, db = (int32_t)(z << 16) >> 20, gq = (int)(two >> 17), k = gq - (int)(t->clip_two >> 17);
            m = FB_MIN(dr, db);
            if (m > 0) {
                m = FB_MIN((m * FB_MIN(k, 32)) >> 5, 320);
                eg = t->axis_g[(gq + m) >> 2];
                er = t->axis_d[(dr - m) >> 2 & 1023]; eb = t->axis_d[(db - m) >> 2 & 1023];
            } else m = 0;
        }

        /* The color table, between its nodes: walk from the lowest corner
         * of the cell to the highest, longest step first. */
        at = (const uint8_t *)t->node + ((eg + er + (eb & 0xFFFF) * FB_NODES) & 0xFFFF);
        f[0] = (int)(eg >> 16); f[1] = (int)(er >> 16); f[2] = (int)(eb >> 16);
        step[0] = G_STEP; step[1] = R_STEP; step[2] = B_STEP;
#define ORDER(a, b) if (f[b] > f[a]) { i = f[a]; f[a] = f[b]; f[b] = i; i = step[a]; step[a] = step[b]; step[b] = i; }
        ORDER(0, 1) ORDER(0, 2) ORDER(1, 2)
#undef ORDER
        cc = 0; cs = 0;
#define NODE(weight) { const fb_node *k = (const fb_node *)(const void *)at; cc += k->cc * (uint32_t)(weight); cs += k->s * (weight); }
        NODE(32 - f[0]) at += step[0];
        NODE(f[0] - f[1]) at += step[1];
        NODE(f[1] - f[2]) at += step[2];
        NODE(f[2])
#undef NODE
        t->c[y * 16 + x]     = (int16_t)((int32_t)(cc << 16) >> 21);
        t->c[y * 16 + x + 8] = (int16_t)((int32_t)cc >> 21);

        /* brightness: green, plus how much this color differs from a gray
         * of the same green, plus grain, through the film's tones */
        z = (uint32_t)((cs >> 5) + m) * 0x10001u;
        w = g[0] + z + ((n1[0] + n2[0]) >> (x & 1) * 8 & 0x00FF00FF) * 2;
        o[0] = ((uint32_t)t->tone[w >> 16] << 16) + (uint32_t)t->tone[w & 0xFFFF];
        w = g[9] + z + ((n1[4] + n2[-4]) >> (x & 1) * 8 & 0x00FF00FF) * 2;
        o[8] = ((uint32_t)t->tone[w >> 16] << 16) + (uint32_t)t->tone[w & 0xFFFF];
    }
}

void fb_copy_c(void *to, const void *from, uint32_t n) { memmove(to, from, n); }
