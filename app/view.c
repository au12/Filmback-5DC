/*
 * view.c - a photo over the whole screen.
 *
 * The screen has 16 colors at a time, but which ones is up to us. So each
 * photo gets 14 of its own; black and white stay for the line below it. They
 * are looked for where the photo has a lot of a color, and also where it has
 * a little of one that nothing else comes near: a cat's eyes are small.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

typedef struct { int32_t n, y, u, v; } cell;
enum { CELLS = 1024, SEEDS = 14 };
_Static_assert(CELLS * sizeof(cell) + 4096 * 2 + 1024 <= sizeof ((viewer *)0)->room, "the cells need more room");

static int apart(int y, int u, int v, const int *c) { y -= c[0]; u -= c[1]; v -= c[2]; return 2 * y * y + 10 * (u * u + v * v); }

static int root(uint32_t n) { uint32_t r = 0, b = 1u << 15; for (; b; b >>= 1) if ((r + b) * (r + b) <= n) r += b; return (int)r; }

/* Which 16 colors. n, y, u, v of a cell: how often, and its colors on average. */
static void choose(viewer *v, int w, int h)
{
    cell *cells = (cell *)(void *)v->room; uint16_t *which = (uint16_t *)(void *)(cells + CELLS);
    int c[16][3] = { { 0, 0, 0 }, { 230, 0, 0 } }, i, k, x, y, used = 0, have = 2, mean[3] = { 0, 0, 0 }, all = 0, turn;
    const uint8_t *cb = v->yuv + w * h, *cr = cb + w * h / 4;
    memset(which, 0, 4096 * 2);
    for (y = 0; y < h; y += 2) for (x = 0; x < w; x += 2) {
        int l = v->yuv[y * w + x], a = *cb++ - 128, b = *cr++ - 128, at;
        at = (l >> 4) << 8 | MAX(0, MIN((a + 64) >> 3, 15)) << 4 | MAX(0, MIN((b + 64) >> 3, 15));
        if (!which[at]) { if (used == CELLS) continue; memset(&cells[used], 0, sizeof *cells); which[at] = (uint16_t)++used; }
        k = which[at] - 1;
        cells[k].n++; cells[k].y += l; cells[k].u += a; cells[k].v += b;
    }
    for (i = 0; i < used; i++) {
        cell *q = &cells[i]; int n = q->n;
        mean[0] += q->y >> 4; mean[1] += q->u >> 4; mean[2] += q->v >> 4; all += n;
        q->y /= n; q->u /= n; q->v /= n;
        q->n = root((uint32_t)n * 16);          /* a little of a color counts for more than its share */
    }
    for (i = 0; i < 3; i++) mean[i] = mean[i] * 16 / MAX(all, 1);
    for (; have < 16; have++) {                 /* always the color that is worst off */
        int most = -1, at = 0;
        for (i = 0; i < used; i++) {
            int near = 1 << 30;
            for (k = 0; k < have; k++) near = MIN(near, apart(cells[i].y, cells[i].u, cells[i].v, c[k]));
            near = MIN(near, 40000) * cells[i].n;
            if (near > most) { most = near; at = i; }
        }
        if (used) { c[have][0] = cells[at].y; c[have][1] = cells[at].u; c[have][2] = cells[at].v; }
    }
    for (turn = 0; turn < 5; turn++) {          /* each into the middle of those that are nearest to it */
        int s[16][4];
        memset(s, 0, sizeof s);
        for (i = 0; i < used; i++) {
            const cell *q = &cells[i]; int best = 1 << 30, at = 0;
            for (k = 0; k < 16; k++) { int d = apart(q->y, q->u, q->v, c[k]); if (d < best) { best = d; at = k; } }
            s[at][0] += q->n; s[at][1] += q->y * q->n; s[at][2] += q->u * q->n; s[at][3] += q->v * q->n;
        }
        for (k = 2; k < 16; k++) if (s[k][0]) for (i = 0; i < 3; i++) c[k][i] = s[k][i + 1] / s[k][0];
    }
    /* a little farther out, because dots can only mix what lies between them */
    for (k = 2; k < 16; k++) for (i = 0; i < 3; i++) c[k][i] += (c[k][i] - mean[i]) / 8;
    for (k = 0; k < 16; k++) {
        int to = k == 0 ? BLACK : k == 1 ? WHITE : 0, l = MAX(0, MIN(c[k][0], 255)), a = MAX(-112, MIN(c[k][1], 112)), b = MAX(-112, MIN(c[k][2], 112));
        if (k > 1) { static const uint8_t others[14] = { COAL, SLATE, GRAY, MIST, RED, EMBER, AMBER, GREEN, SKIN, BROWN, SKY, NAVY, MOSS, ACCENT }; to = others[k - 2]; }
        v->rgb[to][0] = (uint8_t)MAX(0, MIN(l + ((359 * b) >> 8), 255));
        v->rgb[to][1] = (uint8_t)MAX(0, MIN(l - ((88 * a + 183 * b) >> 8), 255));
        v->rgb[to][2] = (uint8_t)MAX(0, MIN(l + ((454 * a) >> 8), 255));
        for (i = 0; i < 3; i++) v->light[to][i] = (int16_t)look_tolight[v->rgb[to][i]];
        v->colors[to] = 3u << 24 | (uint32_t)(16 + l * 219 / 255) << 16 | (uint32_t)(a * 224 / 255 & 255) << 8 | (uint32_t)(b * 224 / 255 & 255);
    }
}

static int closest(const viewer *v, int r, int g, int b)
{
    int i, best = 1 << 30, at = 0;
    for (i = 0; i < 16; i++) {
        int x = v->rgb[i][0] - r, y = v->rgb[i][1] - g, z = v->rgb[i][2] - b, d = 3 * x * x + 5 * y * y + 2 * z * z;
        if (d < best) { best = d; at = i; }
    }
    return at;
}

/* Like photo_row() in draw.c, in the photo's own colors. */
static void dots(viewer *v, int w, int h)
{
    uint8_t *to31 = v->room; int16_t (*owed)[W + 2] = (void *)(v->room + 1024), *line = owed[3], (*tint)[3] = (void *)(line + w), *from = (void *)(tint + w / 2); int i, k, y, l;
    for (l = 0, i = 0; l < 1024; l++) { while (i < 255 && look_tolight[i] < l) i++; to31[l] = (uint8_t)(i >> 3); }
    for (i = 0; i < W; i++) from[i] = (int16_t)(i * w * 16 / W);        /* where each dot is in the photo, in sixteenths */
    memset(v->near, 0xFF, sizeof v->near); memset(owed, 0, 3 * sizeof *owed);
    for (y = 0; y < VIEW_ROWS; y++) {
        int s = (y * 2 + 1) * h * 8 / VIEW_ROWS - 8, y0, y1, f, back = y & 1, run[3] = { 0, 0, 0 }, keep[3] = { 0, 0, 0 };
        const uint8_t *a, *b, *cb, *cr; uint8_t *to = v->dots[y];
        if (s < 0) s = 0;
        y0 = s >> 4; f = s & 15; y1 = MIN(y0 + 1, h - 1);
        a = v->yuv + y0 * w; b = v->yuv + y1 * w; cb = v->yuv + w * h + (y0 >> 1) * (w / 2); cr = cb + w * h / 4;
        for (i = 0; i < w; i++) line[i] = (int16_t)(a[i] * (16 - f) + b[i] * f);
        for (i = 0; i < w / 2; i++) {
            int u = cb[i] - 128, t = cr[i] - 128;
            tint[i][0] = (int16_t)((359 * t) >> 8); tint[i][1] = (int16_t)-((88 * u + 183 * t) >> 8); tint[i][2] = (int16_t)((454 * u) >> 8);
        }
        for (i = 0; i < W; i++) {
            int x = back ? W - 1 - i : i, p = from[x] >> 4, g = from[x] & 15, l0, best, key, rgb[3], before = back ? x + 2 : x, after = x + 1; const int16_t *c = tint[p >> 1];
            l0 = (line[p] * (16 - g) + line[MIN(p + 1, w - 1)] * g + 128) >> 8;
            rgb[0] = l0 + c[0]; rgb[1] = l0 + c[1]; rgb[2] = l0 + c[2];
            for (key = 0, k = 0; k < 3; k++) {
                int e = (run[k] + owed[k][x + 1]) >> 4, most;
                l = look_tolight[rgb[k] < 0 ? 0 : rgb[k] > 255 ? 255 : rgb[k]];
                /* what can't be mixed is let go, or else white dots turn up in a gray sky */
                most = 40 + (l >> 1);
                l += e > most ? most : e < -most ? -most : e;
                l = l < -160 ? -160 : l > 1183 ? 1183 : l;
                rgb[k] = l; key = key << 5 | to31[l < 0 ? 0 : l > 1023 ? 1023 : l];
            }
            best = v->near[key];
            if (best > 15) best = v->near[key] = (uint8_t)closest(v, (key >> 10) * 8 + 4, (key >> 5 & 31) * 8 + 4, (key & 31) * 8 + 4);
            for (k = 0; k < 3; k++) {
                int e = rgb[k] - v->light[best][k];
                run[k] = e * 7; owed[k][after] = (int16_t)(e * 5 + keep[k]); keep[k] = e; owed[k][before] = (int16_t)(owed[k][before] + e * 3);
            }
            to[x >> 1] = (uint8_t)(x & 1 ? (to[x >> 1] & 0x0F) | best << 4 : (to[x >> 1] & 0xF0) | best);
        }
    }
}

/* w x h of brightness, then the two colors at half that each way, in v->yuv. */
void view_make(viewer *v, int w, int h) { choose(v, w, h); dots(v, w, h); }
