/*
 * bake.c - turns a film recipe into the tables the inner loops use.
 *
 * All the color science is here, in ordinary arithmetic, one color at a
 * time: camera color -> screen color -> base print -> the film's curves,
 * colors and tints. It runs once for each film. The result is a table of
 * 17 x 17 x 17 colors; developing a picture only looks things up in it.
 *
 * To change what film looks like, change film_color().
 *
 * The camera has no maths library and no floating point unit, so the few
 * functions needed are written out. They give the same bits on the camera
 * and on a computer.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

/* Canon EOS 5D, from Adobe's DNG Converter by way of dcraw. */
const int16_t fb_matrix_5d[9] = { 6347, -479, -972, -8297, 15954, 2480, -1968, 2131, 7649 };

/* -------------------------------------------------------------- maths */

float fb_log2f(float x)
{
    float t, t2, s = 0; int n = 0, i;
    if (x <= 0) return -40.0f;
    while (x < 0.75f) { x *= 2.0f; n--; }
    while (x >= 1.5f) { x *= 0.5f; n++; }
    t = (x - 1.0f) / (x + 1.0f); t2 = t * t;
    for (i = 11; i > 0; i -= 2) s = s * t2 + 1.0f / (float)i;
    return (float)n + s * t * 2.88539008f;
}

float fb_exp2f(float x)
{
    int n; float f, r = 1.0f; int i;
    if (x < -40.0f) return 0;
    if (x > 40.0f) x = 40.0f;
    n = (int)x; if ((float)n > x) n--;
    f = (x - (float)n) * 0.69314718f;
    for (i = 8; i > 0; i--) r = 1.0f + r * f / (float)i;
    while (n > 0) { r *= 2.0f; n--; }
    while (n < 0) { r *= 0.5f; n++; }
    return r;
}

float fb_powf(float x, float e) { return x <= 0 ? 0 : fb_exp2f(fb_log2f(x) * e); }
float fb_sqrtf(float x) { return fb_powf(x, 0.5f); }

static float srgb(float x)
{
    if (x <= 0) return 0;
    if (x >= 1.0f) return 1.0f;
    return x <= 0.0031308f ? 12.92f * x : 1.055f * fb_powf(x, 1.0f / 2.4f) - 0.055f;
}

static float unsrgb(float x)
{
    if (x <= 0) return 0;
    if (x >= 1.0f) return 1.0f;
    return x <= 0.04045f ? x / 12.92f : fb_powf((x + 0.055f) / 1.055f, 2.4f);
}

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/* The working scale back to light: E 1499 is where green clips. */
static float light(int e)
{
    return (fb_exp2f((float)(e - FB_E_ZERO) * (1.0f / FB_E_STOP)) - 1.0f) * (1.0f / FB_E_KNEE);
}

/* ------------------------------------------------------------- curves */

/* A smooth line through the points that never overshoots between them. */
static float curve_at(const fb_curve *c, float x)
{
    float m0, m1, d, h, t, dl, dr, x0, x1; int k = 0, n = c->n;
    if (n < 2) return x;
    if (x <= c->x[0]) return c->y[0];
    if (x >= c->x[n - 1]) return c->y[n - 1];
    while (x > c->x[k + 1]) k++;
    x0 = c->x[k]; x1 = c->x[k + 1]; h = x1 - x0;
    d = (float)(c->y[k + 1] - c->y[k]) / h;
    dl = k ? (float)(c->y[k] - c->y[k - 1]) / (float)(c->x[k] - c->x[k - 1]) : d;
    dr = k + 2 < n ? (float)(c->y[k + 2] - c->y[k + 1]) / (float)(c->x[k + 2] - c->x[k + 1]) : d;
    m0 = dl * d <= 0 ? 0 : (dl + d) * 0.5f;
    m1 = dr * d <= 0 ? 0 : (dr + d) * 0.5f;
    if (d == 0) m0 = m1 = 0;
    else {
        float a = m0 / d, b = m1 / d, s = a * a + b * b;
        if (s > 9.0f) { s = 3.0f / fb_sqrtf(s); m0 = s * a * d; m1 = s * b * d; }
    }
    t = (x - x0) / h;
    return c->y[k] + t * (h * m0 + t * ((3.0f * (float)(c->y[k + 1] - c->y[k]) - h * (2.0f * m0 + m1))
         + t * (h * (m0 + m1) - 2.0f * (float)(c->y[k + 1] - c->y[k]))));
}

/* ---------------------------------------------------- the look itself */

typedef struct {
    const fb_film *f;
    float m[3][3];                      /* camera color -> sRGB light    */
    float base_a, base_c, gain;
    float curves[3][257];               /* master and own curve together  */
    float hs[7], hr[7], hl[7];
    float layers[3][3], mix[3][3];      /* of the light, and of the print */
    int overlap, mixes;
} look;

/* The base print: contrast like Canon's Standard, with a longer shoulder.
 * 0.125 (three stops under clipping) comes out as middle gray. */
static float base_print(const look *k, float x)
{
    float p;
    if (x <= 0) return 0;
    p = fb_powf(x, k->base_c);
    return (1.0f + k->base_a * k->gain) * p / (p + k->base_a);
}

static float luma(const float *c) { return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; }

/* Bring a color back into range by taking saturation away, not by
 * clipping: dyes overlap, so film can't make a channel vanish on its own. */
static void fit(float *c, float hi)
{
    float y = clampf(luma(c), 0, hi), t = 1.0f; int i;
    for (i = 0; i < 3; i++) {
        float d = c[i] - y;
        if (c[i] < 0 && d < 0)  t = FB_MIN(t, y / -d);
        if (c[i] > hi && d > 0) t = FB_MIN(t, (hi - y) / d);
    }
    if (t < 1.0f) for (i = 0; i < 3; i++) c[i] = y + (c[i] - y) * t;
    for (i = 0; i < 3; i++) c[i] = clampf(c[i], 0, hi);
}

/* Three rows of three: how much of red, green and blue goes into each of them. */
static void through(const float *m, float *v)
{
    const float r = v[0], g = v[1], b = v[2]; int i;
    for (i = 0; i < 3; i++, m += 3) v[i] = m[0] * r + m[1] * g + m[2] * b;
}

/* From a plain print to the film's, 0..255: its layers, curves, colors, tints. */
static void film_look(const look *k, float *v)
{
    const fb_film *f = k->f; int i; float y;

    /* the film's layers hold each other back, and their dyes overlap: this is
     * where films differ most */
    if (k->mixes && !f->bw) { through(k->mix[0], v); fit(v, 255.0f); }

    for (i = 0; i < 3; i++) {
        float x = v[i]; int n = (int)x;
        x -= (float)n;
        v[i] = n >= 255 ? k->curves[i][255]
                        : k->curves[i][n] + (k->curves[i][n + 1] - k->curves[i][n]) * x;
    }

    /* each hue's own saturation, turn and brightness: this is most of what
     * makes one color film differ from another */
    {
        float mx = FB_MAX(v[0], FB_MAX(v[1], v[2])), mn = FB_MIN(v[0], FB_MIN(v[1], v[2])), d = mx - mn;
        if (d > 0.01f) {
            float h, t, s, r, l, w, u, q; int n;
            if (mx == v[0])      h = (v[1] - v[2]) / d + (v[1] < v[2] ? 6.0f : 0.0f);
            else if (mx == v[1]) h = (v[2] - v[0]) / d + 2.0f;
            else                 h = (v[0] - v[1]) / d + 4.0f;
            if (h >= 6.0f) h -= 6.0f;
            n = (int)h; t = h - (float)n;
            s = k->hs[n] + (k->hs[n + 1] - k->hs[n]) * t;
            r = k->hr[n] + (k->hr[n + 1] - k->hr[n]) * t;
            l = k->hl[n] + (k->hl[n + 1] - k->hl[n]) * t;
            w = d >= 24.0f ? 1.0f : d / 24.0f;      /* nearly gray: hands off */
            s = 1.0f + (s - 1.0f) * w; l = 1.0f + (l - 1.0f) * w; r *= w;
            y = luma(v); u = v[2] - y; q = v[0] - y;
            if (r != 0) {
                float r2 = r * r;
                float cs = 1.0f - r2 * (0.5f - r2 * (0.041666667f - r2 * 0.0013888889f));
                float sn = r * (1.0f - r2 * (0.16666667f - r2 * (0.0083333333f - r2 * 0.0001984127f)));
                float u2 = u * cs - q * sn; q = u * sn + q * cs; u = u2;
            }
            u *= s; q *= s; y *= l;
            v[0] = y + q; v[2] = y + u; v[1] = y - (0.299f * q + 0.114f * u) / 0.587f;
        }
    }

    if (f->sat != 100) {
        float c[3]; for (i = 0; i < 3; i++) c[i] = clampf(v[i], 0, 255.0f);
        y = luma(c);
        for (i = 0; i < 3; i++) v[i] = y + (v[i] - y) * (float)f->sat * 0.01f;
    }
    {   /* tints: one for the shadows, one for the highlights */
        float c[3]; for (i = 0; i < 3; i++) c[i] = clampf(v[i], 0, 255.0f);
        y = luma(c) * (1.0f / 255.0f);
        for (i = 0; i < 3; i++) v[i] += (float)f->split_sh[i] * (1.0f - y) + (float)f->split_hi[i] * y;
    }
    {   /* film loses color towards black and white */
        float w = 1.0f;
        y = clampf(luma(v), 0, 255.0f);
        if (y < 24.0f) w = 1.0f - (float)f->fade[0] * 0.01f * (1.0f - y / 24.0f);
        else if (y > 112.0f) w = 1.0f - (y - 112.0f) * ((float)f->fade[1] * 0.01f / 143.0f);
        y = luma(v);
        for (i = 0; i < 3; i++) v[i] = y + (v[i] - y) * w;
    }
    fit(v, 255.0f);
}

/* Light with a color outside sRGB, one of the three below zero: ease it in. */
static void ease(float *v)
{
    float mn = FB_MIN(v[0], FB_MIN(v[1], v[2])), g, y; int i;
    if (mn >= 0) return;
    g = FB_MAX(0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2], 0.0f);
    y = g > 0 ? g / (g - mn) : 0;
    for (i = 0; i < 3; i++) v[i] = g + (v[i] - g) * y;
}

/* rgb: light in the camera's colors, white balanced, 1 = green clips.
 * Out: the finished print, 0..255. */
static void film_color(const look *k, const float *rgb, float *v)
{
    const fb_film *f = k->f; int i, j; float y;

    for (i = 0; i < 3; i++) {
        v[i] = 0;
        for (j = 0; j < 3; j++) v[i] += k->m[i][j] * FB_MAX(rgb[j], 0.0f);
    }
    ease(v);

    if (f->bw) {                        /* black and white: mix, then tone */
        y = 0; j = 0;
        for (i = 0; i < 3; i++) { y += v[i] * (float)f->bw_mix[i]; j += f->bw_mix[i]; }
        y = y / (float)(j ? j : 100);
        v[0] = v[1] = v[2] = FB_MAX(y, 0.0f);
    }

    for (i = 0; i < 3; i++) v[i] = 255.0f * srgb(base_print(k, v[i]));
    film_look(k, v);
}

static int round_i(float x) { return (int)(x < 0 ? x - 0.5f : x + 0.5f); }

/* Camera colors to sRGB, set up so that gray stays gray. */
static int matrix(const int16_t xyz[9], float out[3][3])
{
    static const float s2x[3][3] = { { 0.4124564f, 0.3575761f, 0.1804375f },
                                     { 0.2126729f, 0.7151522f, 0.0721750f },
                                     { 0.0193339f, 0.1191920f, 0.9503041f } };
    float a[3][6]; int i, j, k;
    for (i = 0; i < 3; i++) {
        float s = 0;
        for (j = 0; j < 3; j++) {
            a[i][j] = 0;
            for (k = 0; k < 3; k++) a[i][j] += (float)xyz[i * 3 + k] * 0.0001f * s2x[k][j];
            s += a[i][j];
        }
        if (s < 0.01f && s > -0.01f) return -1;
        for (j = 0; j < 3; j++) { a[i][j] /= s; a[i][j + 3] = i == j ? 1.0f : 0.0f; }
    }
    for (i = 0; i < 3; i++) {           /* invert */
        float p = a[i][i];
        if (p < 0.001f && p > -0.001f) return -1;
        for (j = 0; j < 6; j++) a[i][j] /= p;
        for (k = 0; k < 3; k++) if (k != i) {
            float q = a[k][i];
            for (j = 0; j < 6; j++) a[k][j] -= q * a[i][j];
        }
    }
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) out[i][j] = a[i][j + 3];
    return 0;
}

/* Where the color table's nodes sit along a color difference: close
 * together near gray, where the eye is fussy. 205 is a stop. */
static const int16_t node_d[FB_NODES] = { -1100, -780, -560, -400, -272, -176, -104, -48, 0,
                                          48, 104, 176, 272, 400, 560, 780, 1100 };
static const int16_t node_g[FB_NODES] = { 0, 160, 320, 460, 590, 710, 820, 930, 1040,
                                          1140, 1230, 1310, 1390, 1470, 1560, 1700, 2047 };

static uint32_t axis_entry(const int16_t *node, int x, int step)
{
    int n = 0, fr;
    if (x < node[0]) x = node[0];
    if (x > node[FB_NODES - 1]) x = node[FB_NODES - 1];
    while (n < FB_NODES - 2 && x >= node[n + 1]) n++;
    fr = ((x - node[n]) * 32 + (node[n + 1] - node[n]) / 2) / (node[n + 1] - node[n]);
    return (uint32_t)fr << 16 | (uint32_t)(n * step);
}

/* Each row of LAYERS or MIX brought to 1, so gray stays gray. 0: they change nothing. */
static int rows(const int16_t *m, float *to)
{
    int i, k, on = 0;
    for (i = 0; i < 3; i++, m += 3) for (k = 0; k < 3; k++) {
        *to++ = (float)m[k] / (float)(m[0] + m[1] + m[2]);
        on |= m[k] != (i == k ? 100 : 0);
    }
    return on;
}

static void recipe(look *q, const fb_film *f)
{
    int i, j;
    q->f = f;
    for (i = 0; i < 3; i++) for (j = 0; j < 256; j++) {
        float x = (float)j;
        if (f->exposure) x = 255.0f * srgb(unsrgb(x / 255.0f) * fb_exp2f((float)f->exposure * 0.01f));
        q->curves[i][j] = clampf(curve_at(&f->curve[i + 1], curve_at(&f->curve[0], x)), 0, 255.0f);
    }
    for (i = 0; i < 7; i++) {
        j = i % 6;
        q->hs[i] = (float)f->hue_sat[j] * 0.01f;
        q->hl[i] = (float)f->hue_lum[j] * 0.01f;
        q->hr[i] = (float)f->hue_rot[j] * (3.14159265f / 180.0f);
    }

    q->mixes = rows(f->mix[0], q->mix[0]);
    q->overlap = rows(f->layers[0], q->layers[0]) && !f->bw;
}

/* Contrast like Canon's Standard at 100. Middle gray and white stay put. */
static void set_contrast(look *k, int contrast)
{
    float p, w;
    k->base_c = 1.5f * (float)contrast * 0.01f;
    p = fb_powf(0.125f, k->base_c); w = fb_powf(1.4f, k->base_c);
    k->base_a = 0.82f / (0.18f / p - 1.0f / w);         /* base_print(0.125) = 0.18, and white at 1.4 */
    k->gain = 1.0f / w;
}

void fb_film_look(const fb_film *f, const float *rgb, int n, float *out)
{
    static look k, plain; static float harder[257]; int i, j;
    recipe(&k, f);
    set_contrast(&k, f->contrast); set_contrast(&plain, 100);
    for (i = 0; i < 257; i++) {         /* the light behind each brightness, printed harder or softer; or that light, for LAYERS */
        float lo = 0, hi = 1.4f;
        for (j = 0; j < 20; j++) { float x = (lo + hi) * 0.5f; if (255.0f * srgb(base_print(&plain, x)) < (float)i) lo = x; else hi = x; }
        harder[i] = k.overlap ? (i ? lo : 0) : f->contrast == 100 ? (float)i : i < 1 ? 0 : i > 254 ? 255.0f : 255.0f * srgb(base_print(&k, lo));
    }
    for (; n > 0; n--, rgb += 3, out += 3) {
        for (i = 0; i < 3; i++) {
            float x = clampf(rgb[i], 0, 255.0f); int at = (int)x;
            out[i] = harder[at] + (harder[at + 1] - harder[at]) * (x - (float)at);
        }
        if (k.overlap) {
            through(k.layers[0], out);
            ease(out);
            for (i = 0; i < 3; i++) out[i] = 255.0f * srgb(base_print(&k, clampf(out[i], 0, 1.4f)));
        }
        if (f->bw) {                    /* mixed as light */
            float y = 0; int s = f->bw_mix[0] + f->bw_mix[1] + f->bw_mix[2];
            for (i = 0; i < 3; i++) y += unsrgb(out[i] / 255.0f) * (float)f->bw_mix[i];
            out[0] = out[1] = out[2] = 255.0f * srgb(clampf(y / (float)(s ? s : 100), 0, 1.0f));
        }
        film_look(&k, out);
    }
}

int fb_film_bake(const fb_film *f, const int16_t cam_xyz[9], fb_tables *t)
{
    static look k;
    /* The brightness of a neutral gray at every fourth level. */
    static float neutral[FB_TONE_N / 8 + 2];
    int i, g, r, b, color = 0; float v[3], c[3];

    k.f = f;
    if (matrix(cam_xyz, k.m)) return FB_E_RECIPE;
    set_contrast(&k, f->contrast);
    recipe(&k, f);
    if (k.overlap) for (i = 0; i < 3; i++) {    /* a part of the way from the camera's colors to the print */
        for (g = 0; g < 3; g++) v[g] = k.m[g][i];
        through(k.layers[0], v);
        for (g = 0; g < 3; g++) k.m[g][i] = v[g];
    }

    /* the tone table: neutral grays, all the way along the scale */
    for (i = 0; i <= FB_TONE_N / 8; i++) {
        c[0] = c[1] = c[2] = light(FB_CLAMP(i * 8 - FB_TONE_LO, 0, 3600));
        film_color(&k, c, v);
        neutral[i] = luma(v);
        if (i && neutral[i] < neutral[i - 1]) neutral[i] = neutral[i - 1];
    }
    for (i = 0; i < FB_TONE_N; i++) {
        float a = neutral[i / 8], z = neutral[i / 8 + 1];
        const int v = round_i((a + (z - a) * (float)(i & 7) * 0.125f - 128.0f) * 8.0f);
        t->tone[i] = (int16_t)FB_MAX(v, -1023);     /* a whole block of -1024 is more than fb_dct can add up: it came out white */
    }

    /* grain, measured against the slope of the tone table at middle gray. It
     * is made before the color table because it needs that one's room. */
    i = FB_TONE_LO + FB_E_ZERO + FB_E_STOP * 4;
    fb_grain_make(f, (float)(t->tone[i + 100] - t->tone[i - 100]) / 1600.0f, t);
    t->has_grain = f->grain > 0;

    /* the color table */
    for (g = 0; g < FB_NODES; g++) for (b = 0; b < FB_NODES; b++) for (r = 0; r < FB_NODES; r++) {
        fb_node *n = &t->node[(g * FB_NODES + b) * FB_NODES + r];
        float y, at = (float)(node_g[g] + FB_TONE_LO) * 0.125f, lo, hi, e; int a, z, m, cb, cr;
        c[0] = light(node_g[g] + node_d[r]); c[1] = light(node_g[g]); c[2] = light(node_g[g] + node_d[b]);
        film_color(&k, c, v);
        y = luma(v);
        cb = round_i((v[2] - y) * 0.564f * 8.0f); cr = round_i((v[0] - y) * 0.713f * 8.0f);
        cb = FB_CLAMP(cb, -1023, 1023); cr = FB_CLAMP(cr, -1023, 1023);
        if (cb || cr) color = 1;
        n->cc = ((uint32_t)cr << 16) + (uint32_t)cb;
        /* Which neutral gray is as bright as this color? The table holds
         * how far away it is on the scale; the nearest one if several are. */
        for (a = 0, z = FB_TONE_N / 8; z - a > 1; ) { m = (a + z) / 2; if (neutral[m] < y - 0.02f) a = m; else z = m; }
        lo = neutral[z] > neutral[a] ? (float)a + clampf((y - neutral[a]) / (neutral[z] - neutral[a]), 0, 1.0f) : (float)z;
        for (a = 0, z = FB_TONE_N / 8; z - a > 1; ) { m = (a + z) / 2; if (neutral[m] <= y + 0.02f) a = m; else z = m; }
        hi = neutral[z] > neutral[a] ? (float)a + clampf((y - neutral[a]) / (neutral[z] - neutral[a]), 0, 1.0f) : (float)a;
        e = at < lo ? lo : at > hi ? hi : at;
        n->s = FB_CLAMP(round_i((e - at) * 8.0f), -480, 480) + FB_TONE_LO;
    }
    for (i = 0; i < FB_AXIS_N; i++)
        t->axis_d[i] = axis_entry(node_d, (i < FB_AXIS_N / 2 ? i : i - FB_AXIS_N) * 4 + 2, (int)sizeof(fb_node));
    for (i = 0; i < 1024; i++) t->axis_g[i] = axis_entry(node_g, i * 4 + 2, (int)sizeof(fb_node) * FB_NODES * FB_NODES);

    /* the glow round bright lights: the light it starts at, how much of it
     * comes back, how far away, and in which color */
    t->has_glow = f->hal_amount > 0;
    for (i = 0; i < FB_E_MAX && (t->tone[i + FB_TONE_LO] >> 3) + 128 < f->hal_thresh; i++) { }
    t->hal_from = (int16_t)FB_MIN(round_i(light(i) * 256.0f), 32767);
    t->hal_gain = (int16_t)round_i((float)FB_E_STOP * (fb_log2f((float)FB_MAX(f->hal_amount, 1) * FB_GLOW_AMP) - 5.0f));
    t->hal_radius = (int16_t)FB_CLAMP(round_i((float)f->hal_radius * 1.547f), 4, 64);
    for (i = 0; i < 3; i++) t->hal_tint[i] = (int16_t)(f->hal_tint[i] > 0 ? round_i((float)FB_E_STOP * fb_log2f((float)f->hal_tint[i] / 255.0f)) : -8 * FB_E_STOP);
    for (i = 0; i < FB_LIT_N; i++) {    /* log2(1 + 2^x) */
        float x = (float)(i * 8 + 4 - FB_LIT_LOW) * (1.0f / FB_E_STOP);
        t->lit[i] = i ? round_i((float)FB_E_STOP * (x > 0 ? x + fb_log2f(1.0f + fb_exp2f(-x)) : fb_log2f(1.0f + fb_exp2f(x)))) : 0;
    }
    t->sharp = f->sharp;
    t->wb = f->wb;
    t->bw = !color;
    memcpy(t->name, f->name, sizeof t->name);
    return FB_OK;
}

/* ------------------------------------- one table for each raw channel */

static const uint16_t lg[33] = { 0, 182, 358, 530, 696, 858, 1016, 1169, 1319, 1465, 1607, 1746,
    1882, 2015, 2145, 2272, 2396, 2518, 2637, 2754, 2869, 2982, 3092, 3200, 3307, 3412, 3514,
    3615, 3715, 3812, 3908, 4003, 4096 };       /* log2(1 + i/32) x 4096 */

/* Light in 1/65536ths (65536: green clips at normal exposure) to the
 * working scale. */
int fb_e_of(uint32_t lin)
{
    uint32_t u, m, i; int n = 0, l;
    if (lin > 0x00A00000u) lin = 0x00A00000u;
    u = 65536 + lin * FB_E_KNEE;                /* 1 + 128 L, in 1/65536 */
    m = u; while (m >= 131072) { m >>= 1; n++; }
    /* keep the bits the shift would lose */
    m = n <= 15 ? (u << (15 - n)) & 0x7FFFFFFFu : (u >> (n - 15)) & 0x7FFFFFFFu;
    i = (m >> 26) & 31;
    l = lg[i] + (int)(((uint32_t)(lg[i + 1] - lg[i]) * ((m >> 10) & 0xFFFF) + 32768) >> 16);
    l = FB_E_ZERO + ((FB_E_STOP * (n * 4096 + l) + 2048) >> 12);
    return FB_MIN(l, FB_E_MAX);
}

/* How many stops there are in x, in steps of the working scale. */
int fb_stops(uint32_t x)
{
    uint32_t m, i; int n, l;
    n = 31 - __builtin_clz(x | 1);
    m = (x << (31 - n)) & 0x7FFFFFFFu; i = m >> 26;
    l = lg[i] + (int)(((uint32_t)(lg[i + 1] - lg[i]) * ((m >> 10) & 0xFFFF) + 32768) >> 16);
    return (FB_E_STOP * (n * 4096 + l) + 2048) >> 12;
}

/* From a raw sample straight to the working scale: black level, white
 * balance and brightness in one step. gain and lim are in 1/4096ths; light
 * above lim is cut there. */
void fb_channel_table(uint16_t *t, int black, int white, uint32_t gain, uint32_t lim)
{
    uint32_t range = (uint32_t)(white - black), k, low; int x, e;
    k = (gain << 16) / range;                   /* light a step, x 2^28 */
    low = (37856u * gain) / range;              /* scale a step near black, x 2^12 */
    for (x = 0; x < 4096; x++) {
        int d = x - black;
        if (d <= 0) {
            e = FB_E_ZERO - (int)(((uint32_t)-d * low + 2048) >> 12);
            if (e < 8) e = 8;                   /* tile.c counts on it */
        } else {
            uint32_t l = ((uint32_t)d * k) >> 12;
            e = fb_e_of(l > lim << 4 ? lim << 4 : l);
        }
        t[x] = (uint16_t)e;
    }
}
