/*
 * grain.c - the film's grain.
 *
 * What looks like grain on a color print are the specks of dye that the
 * silver left behind, and on a black and white one the silver itself. They
 * lie anywhere, in many sizes, each a little soft. That is how it is made
 * here: tens of thousands of soft specks in random places, some lighter and
 * some darker, 256 dots across and 128 down, once for each film. The sizes
 * and the strengths were set against scans of real film.
 *
 * A print is far larger than that piece. So two layers of it lie on top of
 * each other, the second one upside down, both cut into patches with ragged
 * edges that come from random places in the piece. No spot of a print looks
 * like another one: there are four million ways to put two patches together,
 * and a print needs less than two thousand.
 *
 * Where each tile's grain comes from follows from its place in the print and
 * from the photo's own number. The same photo always gets the same grain,
 * and anybody who wants to know the grain at one dot can ask for it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

enum { W = FB_GRAIN_W, H = FB_GRAIN_H, SIZES = 8, FAR = 5 };

_Static_assert(offsetof(fb_tables, tone) - offsetof(fb_tables, grain) >= W * H * 2, "the specks need room to add up in");
_Static_assert((H + 8) * W <= W * H * 2, "and some to be put in order");

/* slope: how much the print's brightness changes for a step of the scale in
 * the middle grays. Uses the room of t->node, which is filled in later. */
void fb_grain_make(const fb_film *f, float slope, fb_tables *t)
{
    static const uint8_t size[SIZES] = { 80, 84, 88, 92, 100, 116, 146, 204 };     /* in percent */
    static uint8_t soft[SIZES][8][2 * FAR + 1];     /* how a speck fades out, for each eighth of a dot */
    uint8_t *out = (uint8_t *)t + offsetof(fb_tables, grain);
    int16_t *sum = (int16_t *)(void *)out; uint8_t reach[SIZES], full[SIZES];
    float g = (float)f->grain_size, mid = 0.355f + g * (0.0025f + g * 0.000034f), total = 0, amp;
    uint32_t r = 0x2545F491u; int i, j, k, n;

    memset(sum, 0, W * H * 2);
    for (k = 0; k < SIZES; k++) {
        float s = mid * (float)size[k] * 0.01f;
        reach[k] = (uint8_t)FB_MIN((int)(s * 2.6f + 1.0f), FAR);
        full[k] = (uint8_t)(6400 / size[k]);        /* the larger, the fainter */
        for (j = 0; j < 8; j++) for (i = -FAR; i <= FAR; i++) {
            float d = (float)i - ((float)j - 3.5f) * 0.125f;
            soft[k][j][i + FAR] = (uint8_t)(255.0f * fb_exp2f(-0.72134752f * d * d / (s * s)) + 0.5f);
        }
    }
    for (n = 0; n < W * H; n++) {
        const uint8_t *across, *down; int x, y, far, a;
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        x = (int)(r & (W - 1)); y = (int)(r >> 8 & (H - 1));
        k = (int)(r >> 15 & (SIZES - 1)); far = reach[k];
        across = soft[k][r >> 18 & 7] + FAR; down = soft[k][r >> 21 & 7] + FAR;
        a = r >> 31 ? full[k] : -(int)full[k];
        for (j = -far; j <= far; j++) {
            int16_t *row = sum + ((y + j) & (H - 1)) * W; int q = (down[j] * a) >> 6;
            for (i = -far; i <= far; i++) { int16_t *p = row + ((x + i) & (W - 1)); *p = (int16_t)(*p + ((across[i] * q) >> 8)); }
        }
    }

    for (i = 0; i < W * H; i++) total += (float)(sum[i] * sum[i]);
    /* Two layers, in steps of two on the working scale. They are kept as
     * strips 16 dots wide, a tile's width: eight rows of one are four lines of
     * the processor's cache. What is made here lies in the way of that, so it
     * goes to the end of the room first. */
    amp = (float)f->grain * FB_GRAIN_AMP * 0.35355339f / FB_MAX(slope, 0.05f) / fb_sqrtf(total / (W * H) + 1.0f);
    for (i = 0; i < W * H; i++) { float q = (float)sum[i] * amp; k = (int)(q < 0 ? q - 0.5f : q + 0.5f); out[i] = (uint8_t)(FB_CLAMP(k, -63, 63) + 64); }
    memmove(out + W * H, out, W * H);
    for (k = 0; k < W / 16; k++) for (j = 0; j < H + 8; j++) for (i = 0; i < 16; i++) {
        static const uint8_t place[4] = { 0, 2, 1, 3 };
        out[(k * (H + 8) + j) * 16 + (i & 12) + place[i & 3]] = out[W * H + (j & (H - 1)) * W + k * 16 + i];
    }

    /* Each color has a layer of its own in the film, and they don't share
     * their specks. A dot for each group of four, two of them side by side in
     * a row. 16 times as large, which is what fb_tile_render() adds up. */
    for (i = 0; i < (H + 4) * 16; i++) {
        const uint8_t *q = out + ((i & 15) * (H + 8) + (i / 16 & (H - 1))) * 16; int a = q[0] - 64, b = q[12] - 64;
        if (f->bw) a = b = 0;
        t->tint[i] = ((uint32_t)(a * FB_GRAIN_TINT) << 16) + (uint32_t)(b * FB_GRAIN_TINT * 5 / 4);
    }
}

static uint32_t mixed(uint32_t x) { x *= 2654435761u; x ^= x >> 15; x *= 0x85EBCA6Bu; return x ^ x >> 13; }

/* Where the grain of a row of tiles comes from, each 16 dots across and 8
 * down: the first word for each tile. Layer one is read downwards from
 * there, layer two upwards. down counts the rows of tiles. */
void fb_grain_row(uint32_t down, uint32_t seed, int cols, uint16_t *one, uint16_t *two, uint16_t *tint)
{
    uint32_t salt = seed * 2246822519u, d = mixed(down ^ salt), last1 = ~0u, last2 = ~0u, q1 = 0, q2 = 0, x;
    for (x = 0; x < (uint32_t)cols; x++) {
        /* patches of about 128 x 128; the two layers' edges lie apart */
        uint32_t e = mixed(x + salt), y1 = (down + (e & 7)) >> 4, y2 = (down + 8 + (e >> 3 & 7)) >> 4, at;
        at = y1 * 1024 + ((x + (d & 3) + (y1 * 5 & 7)) >> 3);
        if (at != last1) { last1 = at; q1 = mixed(at + salt); }
        at = y2 * 1024 + ((x + 4 + (d >> 2 & 3) + (y2 * 3 & 7)) >> 3);
        if (at != last2) { last2 = at; q2 = mixed(at ^ ~salt); }
        /* always an even row: two make a line of the cache */
        one[x] = (uint16_t)(((((q1 >> 7) + x) & (W / 16 - 1)) * (H + 8) + ((q1 * 2 + down * 8) & (H - 1))) * 4);
        two[x] = (uint16_t)(((((q2 >> 7) + x) & (W / 16 - 1)) * (H + 8) + ((q2 * 2 - down * 8) & (H - 1)) + 7) * 4);
        tint[x] = (uint16_t)((mixed(e ^ d) & (2 * H - 1)) * 8);
    }
}

/* The grain at one dot of the print, in steps of the working scale. */
int fb_grain_dot(const fb_tables *t, const uint16_t *one, const uint16_t *two, int x, int y)
{
    static const uint8_t place[4] = { 0, 2, 1, 3 };
    const uint8_t *g = (const uint8_t *)t->grain; int in = (x & 12) + place[x & 3], row = (y & 7) * 16;
    return (g[one[x >> 4] * 4 + row + in] + g[two[x >> 4] * 4 - row + in] - 128) * 2;
}
