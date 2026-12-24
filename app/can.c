/*
 * can.c - film cartridges: a shaded cylinder with metal caps, a label that
 * wraps around it, and the film coming out of its slot.
 *
 * Nothing is stored as a picture. Every column of dots knows which way that
 * part of the cylinder faces, so a cartridge can be drawn at any size and
 * turned around. The label designs are Filmback's own.
 *
 * The screen has sixteen colors. A cartridge needs three: its color, a dark
 * one for the side away from the light, and its second color. They go into
 * places of the palette that a screen without photographs doesn't use, three
 * cartridges at a time.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

static const uint8_t place[CANS][3] = { { ACCENT, BROWN, SKIN }, { SKY, NAVY, EMBER }, { MOSS, GREEN, RED } };
static const uint8_t dots[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

/* The root of 1 - x * x, and the angle whose sine is x: both for x in 64ths,
 * in 256ths, the angle as part of a quarter turn. */
static int root(int x) { int s = 0, d = 65536 - x * x * 16; while ((s + 1) * (s + 1) <= d) s++; return s; }
static int angle(int x)
{
    static const uint8_t a[17] = { 0, 10, 20, 31, 41, 52, 63, 74, 85, 97, 110, 124, 138, 154, 173, 196, 255 };
    int p = x < 0 ? -x : x, v;
    if (p > 63) p = 63;
    v = a[p >> 2] + (a[(p >> 2) + 1] - a[p >> 2]) * (p & 3) / 4;
    return x < 0 ? -v : v;
}

static const uint8_t grays[6] = { BLACK, COAL, SLATE, GRAY, MIST, WHITE };
static const int16_t light_of[6] = { 0, 22, 70, 140, 200, 256 };

/* Light, 0..256, as a dot of gray. */
static int gray(int v, int x, int y)
{
    int i = 0;
    while (i < 4 && v >= light_of[i + 1]) i++;
    return grays[i + ((v - light_of[i]) * 16 > dots[(y & 3) * 4 + (x >> 1 & 3)] * (light_of[i + 1] - light_of[i]))];
}

/* How polished tin looks around a cylinder. */
static int tin(int nx)
{
    static const uint8_t t[17] = { 20, 70, 150, 235, 250, 200, 150, 125, 110, 95, 85, 110, 160, 150, 95, 50, 16 };
    int p = nx + 64;
    if (p < 0) p = 0;
    if (p > 127) p = 127;
    return t[p >> 3] + (t[(p >> 3) + 1] - t[p >> 3]) * (p & 7) / 8;
}

/* What is printed where: 0 the film's color, 1 its second, 2 white, 3 black.
 * a: around, 256 is a quarter turn, 0 the front; v: down, 0..255. */
static int label(int design, int a, int v)
{
    int d;
    a = ((a + 512) & 1023) - 512;
    switch (design) {
    case 0: return v > 214 || v < 14;                                       /* bands top and bottom */
    case 1: return v > 150 ? 1 : v > 142 ? 2 : 0;                           /* color over light */
    case 2: d = a + (v - 128) * 3 / 4; return d > 96 && d < 230 ? 1 : d > 236 && d < 252 ? 2 : 0;    /* a sash */
    case 3: return a > 150 || a < -330 ? 1 : a > 138 ? 3 : 0;               /* a wide edge */
    case 4: return v < 64 || v > 196 ? 1 : 0;                               /* a broad belt */
    case 5: d = v - 176; return d >= 0 && d < 60 && d % 20 < 11;            /* three lines */
    case 6: d = (a + 210) * (a + 210) / 3 + (v - 70) * (v - 70); return d < 2600 ? 1 : v > 226 ? 3 : 0;    /* a sun */
    default: if (v < 192) return v < 10; return v > 206 && v < 244 && (a & 63) > 12 ? 1 : 3;     /* frames */
    }
}

/* Part of a column in one light. */
static void column(int x, int from, int to, int v, int i)
{
    uint8_t dot[4]; int k;
    for (k = 0; k < 4; k++) dot[k] = (uint8_t)gray(v, i, k);
    d_column(x, from, to - from, NULL, dot);
}

static int brightness(const uint8_t *c) { return (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000; }

int can_width(int h) { return h * 9 / 8; }

/* h: rows, caps and knob included. turn: 256 is a quarter. out: how much film
 * hangs out on the right, in dots. Returns the x where the film begins. */
int d_can(int x, int y, int h, const film_card *f, int slot, int turn, int out)
{
    int w = can_width(h), r = w / 2, i, k, knob = h * 7 / 100, cap = MAX(h * 6 / 100, 1), dip = h * 5 / 100;
    int top = y + knob, bottom = y + h - 1 - dip, side = x + w;
    const uint8_t *p = place[slot]; uint8_t dark[3]; int tall, around;
    static uint8_t down[200], all[200];
    for (i = 0; i < 3; i++) dark[i] = (uint8_t)(f->accent[i] * 2 / 5);
    d_color(p[0], f->accent); d_color(p[1], dark); d_color(p[2], f->accent2);

    /* the slot's lip, and the film */
    if (out > 0) d_film(side + w * 4 / 100, top + cap + dip + h * 4 / 100, out, h * 66 / 100, h * 40 / 100);
    for (i = 0; i < w * 6 / 100; i++) for (k = top + cap + dip; k < bottom - cap; k++) d_dot(side - 2 + i, k, gray(60 - i * 200 / MAX(w, 1), i, k));

    /* what each row of the label is, if it is the same all around */
    tall = MIN(bottom - top - 2 * dip - 2 * cap, COUNT(down));
    for (k = 0; k < tall; k++) { down[k] = (uint8_t)(k * 256 / tall); all[k] = (uint8_t)label(f->label, 0, down[k]); }
    around = f->label == 2 || f->label == 3 || f->label >= 6;

    for (i = 0; i < w; i++) {
        int nx = (2 * i + 1 - w) * 64 / w, c = root(nx), sag = c * dip >> 8, sheen, lit, y0, y1;
        uint8_t dot[4][4];                                      /* what is printed there, and the row's part of the pattern */
        if (x + i < 0 || x + i >= W) continue;
        lit = (c * 215 - nx * 4 * 120) >> 8;                    /* the light is on the left, in front */
        lit = lit < 0 ? 0 : lit > 256 ? 256 : lit;
        sheen = nx > -44 && nx < -22 ? 11 - (nx < -33 ? -33 - nx : nx + 33) : 0;
        for (k = 0; k < 4; k++) {
            int s = dots[k * 4 + (i >> 1 & 3)];
            dot[0][k] = lit < 60 && lit * 16 / 60 <= s ? BLACK : (lit - 60) * 16 / 110 > s ? p[0] : p[1];
            dot[1][k] = lit * 16 / 190 > s ? p[2] : lit > 90 ? SLATE : BLACK;
            dot[2][k] = (uint8_t)gray(lit, i, k);
            dot[3][k] = lit > 170 && s < 3 ? COAL : BLACK;
            if (sheen * 2 > s + 4) dot[0][k] = dot[1][k] = dot[2][k] = dot[3][k] = WHITE;
        }
        /* the knob on top, and the lid seen a little from above */
        if (nx > -20 && nx < 20) column(x + i, y, top + dip, tin(nx * 3), i);
        if (nx < -20 || nx > 20) column(x + i, top + dip - sag, top + dip + sag, 150 + nx / 2, i);
        else column(x + i, top + dip + 1, top + dip + sag, 150 + nx / 2, i);
        y0 = top + dip + sag; y1 = y0 + 2 * cap + tall;
        column(x + i, y0, y0 + cap, tin(nx), i);
        column(x + i, y1 - cap, y1, tin(nx) * 3 / 4, i);
        y0 += cap;
        if (around && !(i & 1)) { int a = angle(nx) + turn; for (k = 0; k < tall; k++) all[k] = (uint8_t)label(f->label, a, down[k]); }
        d_dot(x + i, y0, BLACK);                                /* the rim's shadow */
        d_column(x + i, y0 + 1, tall - 1, all + 1, dot[0]);
    }

    /* the speed, once it faces us */
    if (h >= 60 && turn > -90 && turn < 90 && f->iso) {
        char t[8]; int font = h >= 130 ? F_TITLE : h >= 90 ? F_HEAD : F_BODY, mid, at = x + r + turn * r / 160, ink, wide, rows = look_fonts[font].cap;
        put(t, sizeof t, "%d", f->iso);
        mid = top + dip * 2 + cap + (h - knob - 2 * cap - 2 * dip) * (f->label == 1 ? 22 : f->label == 6 ? 58 : 40) / 100;
        wide = d_width(font, t);
        ink = brightness(f->accent) > 110 ? BLACK : WHITE;
        if (at - wide / 2 > x + w / 10 && at + wide / 2 < x + w * 9 / 10) {
            d_center(at, mid + rows / 2, font, ink, t);
            if (h >= 130) d_center(at, mid + rows / 2 + 16, F_SMALL, ink, f->kind == FB_BW ? "B&W" : f->kind == FB_SLIDE ? "SLIDE" : f->kind == FB_CINE ? "CINE" : "COLOR");
        }
    }
    return side + w * 4 / 100;
}

/* The loose end of a film: full height, then cut to a tongue. */
void d_film(int x, int y, int w, int h, int tongue)
{
    int i, cut = MAX(w - h * 3 / 2, w * 45 / 100);
    if (x + w > W) w = W - x;
    for (i = 0; i < w; i++) {
        int low = i < cut ? h : i < cut + 18 ? h - (h - tongue) * (i - cut) / 18 : tongue, hole = i % 18, edge = MAX(h / 14, 2);
        column(x + i, y, y + low, 34, i);
        if (hole >= 6 && hole < 14) { d_box(x + i, y + 2, 1, edge, BLACK); if (i < cut) d_box(x + i, y + h - 2 - edge, 1, edge, BLACK); }
        d_dot(x + i, y, SLATE);
    }
}

/* For lists and beside photographs, where only one color is to be had. */
void d_can_small(int x, int y, int h, int color)
{
    int w = can_width(h), i, k;
    for (i = 0; i < w; i++) {
        int nx = (2 * i + 1 - w) * 64 / w, t = tin(nx), c = root(nx);
        for (k = 0; k < h; k++) {
            if (k < h / 8) { if (nx > -22 && nx < 22) d_dot(x + i, y + k, MIST); }
            else if (k < h / 4 || k >= h - h / 8 - 1) d_dot(x + i, y + k, gray(t, i, k));
            else d_dot(x + i, y + k, nx > -38 && nx < -28 ? WHITE : (c * 200 - nx * 480) / 256 * 16 / 90 > dots[(k & 3) * 4 + (i >> 1 & 3)] ? color : BLACK);
        }
    }
    d_box(x + w, y + h / 4 + 1, MAX(w / 9, 2), h - h / 4 - h / 8 - 3, SLATE);
}
