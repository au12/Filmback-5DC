/*
 * stamp.c - the date in the corner, as cameras of the eighties and nineties
 * put it there.
 *
 * Those had a few tiny lamps in their back, behind the film. While the
 * shutter was open they shone the date onto it: orange light, a little soft,
 * with a faint glow around it, and part of the picture from then on. So it is
 * done the same way here: light on top of the picture's light, before the film
 * sees it. It turns the color that the film makes of such a lamp, white on
 * black and white film, gets the film's grain, and hardly shows on a bright
 * sky.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

enum { W = FB_STAMP_W, H = FB_STAMP_H, EDGE = 9 };      /* cells, and the room around the figures */

/* In 1/16ths of a cell. A figure is 22 cells high, 3 % of the picture. */
typedef struct {
    int16_t wide, next, gap;            /* a figure, from one to the next, and between numbers */
    int16_t thick, lean;                /* half a stroke's width; how far the top leans, in 1/64ths of the height */
    uint8_t dots, order, light[3];      /* made of dots; 0: year first, 1: year last; red, green, blue, 100: where the sensor ends */
} look;

static const look looks[3] = {
    { 172, 250, 170, 17, 9, 0, 0, { 190, 46, 3 } },     /* seven strokes, leaning: '98 12 24 */
    { 160, 232, 200, 21, 0, 0, 1, { 200, 62, 4 } },     /* upright, amber: 12 24 '98 */
    { 200, 268, 150, 21, 0, 1, 0, { 210, 30, 3 } },     /* small dots, redder: 98.12.24 */
};

/* the seven strokes: from, to; x 0 or 1, y 0..2 */
static const uint8_t stroke[7][4] = { {0,0,1,0}, {1,0,1,1}, {1,1,1,2}, {0,2,1,2}, {0,1,0,2}, {0,0,0,1}, {0,1,1,1} };
static const uint8_t lit[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
/* five dots across, seven down */
static const uint8_t dot[10][7] = {
    { 14, 17, 17, 17, 17, 17, 14 }, { 4, 6, 4, 4, 4, 4, 14 }, { 14, 17, 16, 8, 4, 2, 31 }, { 31, 8, 4, 8, 16, 17, 14 }, { 8, 12, 10, 9, 31, 8, 8 },
    { 31, 1, 15, 16, 16, 17, 14 }, { 12, 2, 1, 15, 17, 17, 14 }, { 31, 16, 8, 4, 2, 2, 2 }, { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 30, 16, 8, 6 } };

static int root(int v) { int s = 0, b = 1 << 14; for (; b; b >>= 1) if ((s + b) * (s + b) <= v) s += b; return s; }

/* Light from a stroke, wherever it is within reach. All in 1/16ths of a cell. */
static void line(uint8_t *m, int x0, int y0, int x1, int y1, int r)
{
    int x, y, dx = x1 - x0, dy = y1 - y0, all = dx * dx + dy * dy;
    int l = FB_MAX((FB_MIN(x0, x1) - r) / 16 - 1, 0), h = FB_MIN((FB_MAX(x0, x1) + r) / 16 + 1, W - 1);
    int t = FB_MAX((FB_MIN(y0, y1) - r) / 16 - 1, 0), b = FB_MIN((FB_MAX(y0, y1) + r) / 16 + 1, H - 1);
    for (y = t; y <= b; y++) for (x = l; x <= h; x++) {
        int px = x * 16 + 8 - x0, py = y * 16 + 8 - y0, k = all ? FB_CLAMP(((px * dx + py * dy) * 64) / all, 0, 64) : 0, v;
        px -= dx * k / 64; py -= dy * k / 64;
        v = (r + 8 - root(px * px + py * py)) * 14;
        v = FB_CLAMP(v, 0, 224);
        if (v > m[y * W + x]) m[y * W + x] = (uint8_t)v;
    }
}

static void figure(uint8_t *m, const look *k, int x, int y, int n)
{
    int i, j; const int tall = 22 * 16;
    if (k->dots) {
        for (j = 0; j < 7; j++) for (i = 0; i < 5; i++) if (dot[n][j] >> i & 1) { int a = x + i * k->wide / 4, b = y + j * tall / 6; line(m, a, b, a, b, k->thick); }
        return;
    }
    for (i = 0; i < 7; i++) if (lit[n] >> i & 1) {
        const uint8_t *s = stroke[i]; int c = s[1] != s[3] ? 0 : k->thick + 9, d = s[1] != s[3] ? k->thick + 9 : 0;     /* the strokes don't touch */
        int y0 = s[1] * tall / 2 + d, y1 = s[3] * tall / 2 - d;
        line(m, x + s[0] * k->wide + c + (tall - y0) * k->lean / 64, y + y0, x + s[2] * k->wide - c + (tall - y1) * k->lean / 64, y + y1, k->thick);
    }
}

/* style: 1..3. date: as the camera writes it, 2026:12:24 09:41:07. pw, ph: the
 * print. room: 16 KB to work in. Returns 0 if there is nothing to show: the camera doesn't know the
 * date. */
int fb_stamp_make(fb_stamp *s, int style, const char *date, int pw, int ph, void *room)
{
    static const uint8_t at[3] = { 2, 5, 8 }; const look *k = &looks[FB_CLAMP(style, 1, 3) - 1];
    uint8_t *m = s->m; int i, j, c, x, y, n[3], end; uint32_t *sum = room; uint8_t *old = (uint8_t *)room + W * sizeof *sum, *soft = old + W * H;
    for (i = 0; i < 10; i++) if (i == 4 || i == 7 ? date[i] != ':' : date[i] < '0' || date[i] > '9') return 0;
    for (i = 0; i < 3; i++) n[i] = (date[at[i]] - '0') * 10 + date[at[i] + 1] - '0';
    if (!n[1] || !n[2] || n[1] > 12 || n[2] > 31) return 0;
    memset(m, 0, W * H);
    x = EDGE * 16; y = EDGE * 16;
    for (i = 0; i < 3; i++) {
        j = k->order ? (i + 1) % 3 : i;
        if (!j && !k->dots) {                                   /* the short stroke for the century */
            line(m, x + 24 + 22 * 16 * k->lean / 64, y, x + 8 + 18 * 16 * k->lean / 64, y + 5 * 16, k->thick * 3 / 4);
            x += k->next / 2;
        }
        figure(m, k, x, y, n[j] / 10); x += k->next;
        figure(m, k, x, y, n[j] % 10); x += k->next;
        if (k->dots && i < 2) line(m, x + 6, y + 22 * 16, x + 6, y + 22 * 16, k->thick);
        x += i < 2 ? k->gap : 0;
    }
    end = (x + EDGE * 16) / 16;

    /* the glow around it: what gets lost in the film's base */
    for (j = 0; j < 2; j++) {
        uint8_t *p = m;
        memset(sum, 0, W * sizeof *sum);
        for (y = 0; y < H + 4; y++) {                           /* nine rows, softened downwards */
            for (x = 0; x < W; x++) { if (y < H) sum[x] += m[y * W + x]; if (y >= 9) sum[x] -= old[(y - 9) * W + x]; }
            if (y < H) memcpy(old + y * W, m + y * W, W);
            if (y >= 4) for (x = 0, c = 0; x < W + 4; x++) {
                if (x < W) c += (int)sum[x];
                if (x >= 9) c -= (int)sum[x - 9];
                if (x >= 4) soft[(y - 4) * W + x - 4] = (uint8_t)(c / 81);
            }
        }
        for (i = 0; i < W * H; i++, p++) { int v = soft[i] * (j ? 5 : 9) / 32 + old[i] * (j ? 32 : 31) / 32; *p = (uint8_t)FB_MIN(v, 255); }
    }

    s->cell = FB_MAX(ph * 16 / 728, 16);                        /* dots, x16 */
    s->w = end * s->cell / 16; s->h = H * s->cell / 16;
    s->x = pw - pw * 5 / 100 - s->w + EDGE * s->cell / 16; s->y = ph - ph * 6 / 100 - s->h + EDGE * s->cell / 16;
    s->step = 65536 * 16 / s->cell;
    for (c = 0; c < 3; c++) for (i = 0; i < 256; i++) s->e[c][i] = (int16_t)(i < 3 ? -4096 : fb_e_of((uint32_t)(i * i) * k->light[c] / 100) + FB_LIT_LOW);
    return s->x > 0 && s->y > 0;
}

/* How much of the lamp's light there is at a dot of the print, 0..255. */
int fb_stamp_at(const fb_stamp *s, int x, int y)
{
    int u, v, a, b; const uint8_t *m;
    if ((unsigned)(x -= s->x) >= (unsigned)s->w || (unsigned)(y -= s->y) >= (unsigned)s->h) return 0;
    u = FB_CLAMP(x * s->step + s->step / 2 - 32768, 0, (W - 1) * 65536 - 1); v = FB_CLAMP(y * s->step + s->step / 2 - 32768, 0, (H - 1) * 65536 - 1);
    m = s->m + (v >> 16) * W + (u >> 16); a = u >> 11 & 31; b = v >> 11 & 31;
    return ((m[0] * (32 - a) + m[1] * a) * (32 - b) + (m[W] * (32 - a) + m[W + 1] * a) * b + 512) >> 10;
}

/* Light on light, both on the working scale. e: from fb_stamp.e */
int fb_stamp_add(int was, int e, const int32_t *add)
{
    int k = e - was;
    return k <= 0 ? was : FB_MIN(was + (int)add[FB_MIN(k >> 3, FB_LIT_N - 1)], FB_E_MAX);
}

/* A row of raw samples. row: its first dot in the print; odd: a row of green
 * and blue, not of red and green. */
void fb_stamp_row(const fb_stamp *s, uint16_t *row, int y, int odd, const int32_t *add)
{
    int x, m;
    if ((unsigned)(y - s->y) >= (unsigned)s->h) return;
    for (x = s->x; x < s->x + s->w; x++) if ((m = fb_stamp_at(s, x, y)) > 2) row[x] = (uint16_t)fb_stamp_add(row[x], s->e[odd + (x & 1)][m], add);
}
