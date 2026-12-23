/*
 * bake.c - turns a film recipe into the tables the inner loops use.
 *
 * All the colour science is here, in ordinary arithmetic, one colour at a
 * time: camera colour -> screen colour -> base print -> the film's curves,
 * colours and tints. It runs once for each film. The result is a table of
 * 17 x 17 x 17 colours; developing a picture only looks things up in it.
 *
 * To change what film looks like, change film_colour().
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
    float m[3][3];                      /* camera colour -> sRGB light    */
    float base_a, base_c, gain;
    float curves[3][257];               /* master and own curve together  */
    float hs[7], hr[7], hl[7];
} look;

/* The base print: contrast like Canon's Standard, with a longer shoulder.
 * 0.125 (three stops under clipping) comes out as middle grey. */
static float base_print(const look *k, float x)
{
    float p;
    if (x <= 0) return 0;
    p = fb_powf(x, k->base_c);
    return (1.0f + k->base_a * k->gain) * p / (p + k->base_a);
}

static float luma(const float *c) { return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; }

/* Bring a colour back into range by taking saturation away, not by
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

/* rgb: light in the camera's colours, white balanced, 1 = green clips.
 * Out: the finished print, 0..255. */
static void film_colour(const look *k, const float *rgb, float *v)
{
    const fb_film *f = k->f; int i, j; float y;

    for (i = 0; i < 3; i++) {
        v[i] = 0;
        for (j = 0; j < 3; j++) v[i] += k->m[i][j] * FB_MAX(rgb[j], 0.0f);
    }
    /* colours outside sRGB: ease them in */
    {
        float mn = FB_MIN(v[0], FB_MIN(v[1], v[2]));
        if (mn < 0) {
            y = FB_MAX(0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2], 0.0f);
            y = y > 0 ? y / (y - mn) : 0;
            { float g = FB_MAX(0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2], 0.0f);
              for (i = 0; i < 3; i++) v[i] = g + (v[i] - g) * y; }
        }
    }

    if (f->bw) {                        /* black and white: mix, then tone */
        y = 0; j = 0;
        for (i = 0; i < 3; i++) { y += v[i] * (float)f->bw_mix[i]; j += f->bw_mix[i]; }
        y = y / (float)(j ? j : 100);
        v[0] = v[1] = v[2] = FB_MAX(y, 0.0f);
    }

    for (i = 0; i < 3; i++) {
        float x = 255.0f * srgb(base_print(k, v[i])); int n = (int)x;
        x -= (float)n;
        v[i] = n >= 255 ? k->curves[i][255]
                        : k->curves[i][n] + (k->curves[i][n + 1] - k->curves[i][n]) * x;
    }

    /* each hue's own saturation, turn and brightness: this is most of what
     * makes one colour film differ from another */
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
            w = d >= 24.0f ? 1.0f : d / 24.0f;      /* nearly grey: hands off */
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
    {   /* film loses colour towards black and white */
        float w = 1.0f;
        y = clampf(luma(v), 0, 255.0f);
        if (y < 24.0f) w = 0.586f + y * (0.414f / 24.0f);
        else if (y > 112.0f) w = 1.0f - (y - 112.0f) * (0.547f / 143.0f);
        y = luma(v);
        for (i = 0; i < 3; i++) v[i] = y + (v[i] - y) * w;
    }
    fit(v, 255.0f);
}

static int round_i(float x) { return (int)(x < 0 ? x - 0.5f : x + 0.5f); }

/* Camera colours to sRGB, set up so that grey stays grey. */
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

/* Where the colour table's nodes sit along a colour difference: close
 * together near grey, where the eye is fussy. 205 is a stop. */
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

static void grain_tile(const fb_film *f, float slope, uint32_t *out)
{
    /* Random dots, softened to the size of the film's grain, then scaled
     * so that they show with the right strength in the middle greys. */
    enum { D = FB_GRAIN_DIM };
    int16_t *g = (int16_t *)out;
    uint32_t r = 0x2545F491u; float k1, k0, sum = 0, amp; int x, y, i, pass;
    float sig = 0.45f + (float)f->grain_size * 0.012f;
    /* a 3-tap blur's strength for this size, used twice each way */
    k1 = sig * sig * 0.25f; if (k1 > 0.3333f) k1 = 0.3333f;
    k0 = 1.0f - 2.0f * k1;
    for (i = 0; i < D * D; i++) {
        int s = 0, j;
        for (j = 0; j < 4; j++) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; s += (int)(r & 0xFFF) - 2048; }
        g[i] = (int16_t)s;
    }
    for (pass = 0; pass < 2; pass++) {
        for (y = 0; y < D; y++) {
            int16_t *p = g + y * D; float a = p[D - 1], b = p[0], first = p[0], c;
            for (x = 0; x < D; x++) { c = x + 1 < D ? (float)p[x + 1] : first; p[x] = (int16_t)round_i(k0 * b + k1 * (a + c)); a = b; b = c; }
        }
        for (x = 0; x < D; x++) {
            int16_t *p = g + x; float a = p[(D - 1) * D], b = p[0], first = p[0], c;
            for (y = 0; y < D; y++) { c = y + 1 < D ? (float)p[(y + 1) * D] : first; p[y * D] = (int16_t)round_i(k0 * b + k1 * (a + c)); a = b; b = c; }
        }
    }
    for (i = 0; i < D * D; i++) sum += (float)g[i] * (float)g[i];
    sum = fb_sqrtf(sum / (D * D));
    amp = (float)f->grain * 0.115f / FB_MAX(slope, 0.05f) / FB_MAX(sum, 1.0f);
    for (i = 0; i < D * D; i++) g[i] = (int16_t)FB_CLAMP(round_i((float)g[i] * amp), -127, 127);
    for (i = 0; i < D * D / 2; i++) out[i] = ((uint32_t)g[2 * i + 1] << 16) + (uint32_t)g[2 * i];
    for (i = 0; i < 4 * D / 2; i++) out[D * D / 2 + i] = out[i];
}

int fb_film_bake(const fb_film *f, const int16_t cam_xyz[9], fb_tables *t)
{
    static look k;
    /* The brightness of a neutral grey at every fourth level. */
    static float neutral[FB_TONE_N / 8 + 2];
    int i, j, g, r, b, colour = 0; float v[3], c[3];

    k.f = f;
    if (matrix(cam_xyz, k.m)) return FB_E_RECIPE;
    k.gain = 1.0f;
    k.base_c = 1.5f * (float)f->contrast * 0.01f;
    {   /* solve for middle grey: base_print(0.125) = 0.18, and white at 1.4 */
        float p = fb_powf(0.125f, k.base_c), w = fb_powf(1.4f, k.base_c);
        k.base_a = 0.82f / (0.18f / p - 1.0f / w);
        k.gain = 1.0f / w;
    }
    for (i = 0; i < 3; i++) for (j = 0; j < 256; j++) {
        float x = (float)j;
        if (f->exposure) x = 255.0f * srgb(unsrgb(x / 255.0f) * fb_exp2f((float)f->exposure * 0.01f));
        k.curves[i][j] = clampf(curve_at(&f->curve[i + 1], curve_at(&f->curve[0], x)), 0, 255.0f);
    }
    for (i = 0; i < 7; i++) {
        j = i % 6;
        k.hs[i] = (float)f->hue_sat[j] * 0.01f;
        k.hl[i] = (float)f->hue_lum[j] * 0.01f;
        k.hr[i] = (float)f->hue_rot[j] * (3.14159265f / 180.0f);
    }

    /* the tone table: neutral greys, all the way along the scale */
    for (i = 0; i <= FB_TONE_N / 8; i++) {
        c[0] = c[1] = c[2] = light(FB_CLAMP(i * 8 - FB_TONE_LO, 0, 3600));
        film_colour(&k, c, v);
        neutral[i] = luma(v);
        if (i && neutral[i] < neutral[i - 1]) neutral[i] = neutral[i - 1];
    }
    for (i = 0; i < FB_TONE_N; i++) {
        float a = neutral[i / 8], z = neutral[i / 8 + 1];
        t->tone[i] = (int16_t)round_i((a + (z - a) * (float)(i & 7) * 0.125f - 128.0f) * 8.0f);
    }

    /* the colour table */
    for (g = 0; g < FB_NODES; g++) for (b = 0; b < FB_NODES; b++) for (r = 0; r < FB_NODES; r++) {
        fb_node *n = &t->node[(g * FB_NODES + b) * FB_NODES + r];
        float y, at = (float)(node_g[g] + FB_TONE_LO) * 0.125f, lo, hi, e; int a, z, m, cb, cr;
        c[0] = light(node_g[g] + node_d[r]); c[1] = light(node_g[g]); c[2] = light(node_g[g] + node_d[b]);
        film_colour(&k, c, v);
        y = luma(v);
        cb = round_i((v[2] - y) * 0.564f * 8.0f); cr = round_i((v[0] - y) * 0.713f * 8.0f);
        cb = FB_CLAMP(cb, -1023, 1023); cr = FB_CLAMP(cr, -1023, 1023);
        if (cb || cr) colour = 1;
        n->cc = ((uint32_t)cr << 16) + (uint32_t)cb;
        /* Which neutral grey is as bright as this colour? The table holds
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

    /* grain, measured against the slope of the tone table at middle grey */
    i = FB_TONE_LO + FB_E_ZERO + FB_E_STOP * 4;
    grain_tile(f, (float)(t->tone[i + 100] - t->tone[i - 100]) / 1600.0f, t->grain);
    t->has_grain = f->grain > 0;

    /* the glow round bright lights */
    t->has_glow = f->hal_amount > 0;
    for (i = 0; i < 256; i++)
        t->glow_map[i] = (uint8_t)(i <= f->hal_thresh ? 0 : (i - f->hal_thresh) * 255 / (255 - f->hal_thresh));
    for (i = 0; i < 3; i++) c[i] = (float)f->hal_tint[i] * (float)f->hal_amount * 0.01f / 255.0f;
    {
        float y = luma(c);
        t->hal_y  = (int16_t)round_i(y * 4096.0f);
        t->hal_cb = (int16_t)round_i((c[2] - y) * 0.564f * 4096.0f);
        t->hal_cr = (int16_t)round_i((c[0] - y) * 0.713f * 4096.0f);
    }
    t->hal_radius = f->hal_radius;
    t->sharp = f->sharp;
    t->bw = !colour;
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
