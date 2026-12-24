/*
 * develop.c - one frame, start to finish.
 *
 *   read the header -> meter the small built-in picture -> find where the
 *   right half of the raw data starts -> measure black -> then, sixteen
 *   rows at a time: unpack both halves, render, write.
 *
 * The raw is only ever read. Everything the engine keeps is in the memory
 * the caller gave it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"
#include "exif.h"

#define OUT_SLACK 4096                  /* more than one tile can take    */
#define GLOW_W 192
#define GLOW_H 128
#define MAX_MCU (FB_MAX_W / 16 + 1)
#define GROUP 16                        /* pieces rendered before any is coded */

/* A finished 16 x 16 piece of the picture, ready for the coder. */
typedef struct { int16_t y[256], c[128]; } piece;

/* A small copy of the picture, put together from the averages of 8 x 8
 * samples that the coder works out anyway. */
typedef struct {
    int      w, h;
    uint8_t  *y, *c[2];
    uint32_t sum[FB_PROOF_MAX], sumc[2][FB_PROOF_MAX / 2];      /* count << 16 | total */
} view;

typedef struct {
    /* the small, busy things first and together */
    fb_tile   tile;
    fb_block  ql, qc;                   /* one for brightness, one for color */
    fb_codes  code[4];
    fb_out    out;
    int       dc[3];
    piece     piece[GROUP] __attribute__((aligned(32)));

    fb_stream left, right;
    fb_huff   huff;
    uint16_t  chan[3][4096];            /* raw sample -> working scale    */
    uint32_t  gline[MAX_MCU * 16], cline[MAX_MCU * 16], spare[32];
    uint32_t  no_grain[FB_GRAIN_DIM / 2 * 8];
    int16_t   dcs[2][MAX_MCU * 2], dcc[2][MAX_MCU];
    uint16_t  glow_edge[2][MAX_MCU + 1];
    uint16_t  glow[GLOW_W * GLOW_H];
    view      view[2];                  /* for the print's header, for the screen */
    uint8_t   small[FB_THUMB_W * FB_THUMB_H * 3 / 2];
    uint8_t   thumb[FB_THUMB_MAX];

    const fb_work *w; const fb_io *io; const fb_tables *t; const fb_opts *o; fb_result *r;
    fb_job    write[3]; int cur; uint32_t file_off; int write_failed;
    uint32_t  head;                     /* bytes before the picture data  */
    int       iso;

    uint32_t  clean[2][FB_CLEAN / 4];   /* at the end: only this isn't cleared first */
} work;

uint32_t fb_need(int part)
{
    switch (part) {
    case FB_M_ROWS: return FB_RING_ROWS * FB_STRIDE * 2 + 32;
    case FB_M_IN:   return 4 * FB_CHUNK;
    case FB_M_OUT:  return 3 * (FB_CHUNK + OUT_SLACK);
    case FB_M_MISC: return (sizeof(work) + 63) & ~31u;
    }
    return 0;
}

/* -------------------------------------------------------------- output */

static uint8_t *out_buf(work *k, int i)
{
    return k->w->part[FB_M_OUT] + i * (FB_CHUNK + OUT_SLACK) + k->w->uncached;
}

static void send(work *k, uint32_t n)
{
    /* Three buffers: the card may still be taking the end of the last one
     * while this one waits its turn. */
    fb_job *j = &k->write[k->cur]; const uint8_t *from = out_buf(k, k->cur); uint8_t *to; uint32_t more, i;
    more = (uint32_t)(k->out.p - from) - n;
    j->file = FB_FILE_PRINT; j->write = 1;
    j->buf = k->w->part[FB_M_OUT] + k->cur * (FB_CHUNK + OUT_SLACK);
    j->off = k->file_off; j->len = n; j->got = 0; j->busy = 0;
    k->cur = k->cur == 2 ? 0 : k->cur + 1;
    if (k->write[k->cur].len) {
        k->io->finish(k->io->ctx, &k->write[k->cur]);
        if (k->write[k->cur].got != (int32_t)k->write[k->cur].len) k->write_failed = 1;
        k->write[k->cur].len = 0;
    }
    to = out_buf(k, k->cur);
    for (i = 0; i < more; i++) to[i] = from[n + i];
    k->out.p = to + more;
    k->file_off += n;
    k->io->start(k->io->ctx, j);
}

static void drain(work *k)
{
    int i;
    for (i = 0; i < 3; i++) if (k->write[i].len) {
        k->io->finish(k->io->ctx, &k->write[i]);
        if (k->write[i].got != (int32_t)k->write[i].len) k->write_failed = 1;
        k->write[i].len = 0;
    }
}

/* ------------------------------------------- metering, glow, the proof */

/* What the small picture's 8 bits mean, in light. Measured from a 350D's
 * raw; four from a real 5D agree with it within 3 %. */
static uint32_t small_light(int v)
{
    static const uint8_t  at[12] = { 0, 20, 40, 60, 82, 105, 128, 150, 176, 200, 225, 255 };
    static const uint16_t is[12] = { 0, 1606, 3015, 4457, 6291, 8454, 12124, 17039, 24576, 34734, 47186, 65535 };
    int i = 0;
    while (i < 10 && v >= at[i + 1]) i++;
    return is[i] + (uint32_t)((is[i + 1] - is[i]) * (v - at[i])) / (uint32_t)(at[i + 1] - at[i]);
}

/* Reads the small picture and leaves its brightness, on the working scale,
 * in the lower 11 bits of k->glow. Returns 0 if there is none to read. */
static int meter_read(work *k, uint32_t gr, uint32_t gb)
{
    const fb_raw *r = &k->r->raw; uint32_t x, y, c, off, row = (uint32_t)r->small_w * 3;
    uint32_t *lin = k->clean[0]; fb_job j; const uint8_t *p = k->w->part[FB_M_IN] + (k->io->fresh ? 0 : k->w->uncached);
    if (!r->small_at || r->small_w != 2 * GLOW_W || r->small_h != 2 * GLOW_H) return 0;
    /* light times weight in the gray, for each color */
    for (c = 0; c < 3; c++) for (x = 0; x < 256; x++) {
        uint32_t l = small_light((int)x), g = c == 0 ? gr : c == 1 ? 4096 : gb;
        l = ((l >> 2) * (g >> 2)) >> 8;                         /* white balanced */
        lin[c * 256 + x] = (l * (c == 0 ? 64u : c == 1 ? 166u : 26u)) >> 10;   /* / 4 pixels */
    }
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = k->w->part[FB_M_IN];
    for (y = 0; y < GLOW_H; y++) {
        off = r->small_at + y * 2 * row;
        if (off < j.off || off + 2 * row > j.off + j.len) {
            j.off = off & ~511u; j.len = 4 * FB_CHUNK; j.got = 0;
            if (j.off + j.len > r->small_at + 2 * GLOW_H * row) j.len = r->small_at + 2 * GLOW_H * row - j.off;
            k->io->start(k->io->ctx, &j); k->io->finish(k->io->ctx, &j);
            if (k->io->fresh) k->io->fresh(k->io->ctx, j.buf, j.len);
            if (j.got != (int32_t)j.len) return 0;
        }
        for (x = 0; x < GLOW_W; x++) {
            const uint8_t *a = p + (off - j.off) + x * 6, *b = a + row; uint32_t s, q[4] = { 0, 0, 0, 0 }, top; int e;
            for (c = 0; c < 3; c++) { q[0] += lin[c * 256 + a[c]]; q[1] += lin[c * 256 + a[c + 3]]; q[2] += lin[c * 256 + b[c]]; q[3] += lin[c * 256 + b[c + 3]]; }
            s = q[0] + q[1] + q[2] + q[3];
            top = FB_MAX(FB_MAX(q[0], q[1]), FB_MAX(q[2], q[3])) * 4;
            e = fb_e_of(s);             /* and above it, how much brighter the brightest of the four is */
            k->glow[y * GLOW_W + x] = (uint16_t)(e | (top > s + s / 4 ? FB_MIN((fb_e_of(top) - e) >> 4, 31) << 11 : 0));
        }
    }
    return 1;
}

/* How much lighter or darker to print, in 1/100 stop: moves the picture's
 * middle part of the way to middle gray, and never blows out highlights. */
static int meter(const work *k)
{
    static uint32_t hist[64]; uint32_t n = 0, s = 0; int x, y, i, mid, high, want, room;
    memset(hist, 0, sizeof hist);
    for (y = 4; y < GLOW_H - 4; y++) for (x = 6; x < GLOW_W - 6; x++) {
        /* the center counts double */
        uint32_t wt = x > 48 && x < 144 && y > 32 && y < 100 ? 2 : 1;
        hist[(k->glow[y * GLOW_W + x] & 2047) >> 5] += wt; n += wt;
    }
    for (i = 0; i < 63 && s + hist[i] < n / 2; i++) s += hist[i];
    mid = i * 32 + 16;
    for (; i < 63 && s + hist[i] < n - n / 50; i++) s += hist[i];
    high = i * 32 + 16;
    want = (864 - mid) * 100 / FB_E_STOP * 55 / 100;     /* 864: middle gray */
    room = (1420 - high) * 100 / FB_E_STOP;
    if (want > 0 && want > room) want = room > 0 ? room : 0;
    return FB_CLAMP(want, -70, 120);
}

/* Turns k->glow from brightness into the glow around bright lights. */
static int glow_make(work *k, int ev)
{
    const fb_tables *t = k->t; uint16_t *g = k->glow; int i, x, y, n, pass, any = 0;
    int shift = ev * FB_E_STOP / 100;
    uint16_t *near = (uint16_t *)(void *)k->clean[0];   /* both of them: nothing is in there yet */
    uint32_t var, k1, k0;                               /* in 1/256ths */
    for (i = 0; i < GLOW_W * GLOW_H; i++) {
        int e = (g[i] & 2047) + (g[i] >> 11) * 16, v = (t->tone[FB_CLAMP(e + shift, 0, FB_E_MAX) + FB_TONE_LO] >> 3) + 128;
        /* a lamp that has run out of the scale is much brighter than white paper */
        v = t->glow_map[FB_CLAMP(v, 0, 255)] * (64 + FB_CLAMP((e - 1180) * 4, 0, 960));
        g[i] = (uint16_t)(v >> 4);
        any |= g[i];
    }
    if (!any) return 0;
    /* the radius is in pixels of a 2496 wide picture, as in Soup Engine */
    var = (uint32_t)(t->hal_radius * t->hal_radius) * 256 * 59 / 30000;
    n = (int)(var / 128) + 1; if (n > 12) n = 12;
    k1 = var / (uint32_t)(2 * n); if (k1 > 85) k1 = 85;
    k0 = 256 - 2 * k1;
    /* light that comes back from the film's base: most of it close by, and
     * some of it from farther */
    for (pass = 0; pass < 2 * n + 4; pass++) {
        if (pass == n) { memcpy(near, g, sizeof k->glow); k1 = 85; k0 = 86; }
        for (y = 0; y < GLOW_H; y++) {
            uint16_t *p = g + y * GLOW_W; uint32_t a = p[0], b = p[0], c;
            for (x = 0; x < GLOW_W; x++) { c = x + 1 < GLOW_W ? p[x + 1] : b; p[x] = (uint16_t)((k0 * b + k1 * (a + c) + 128) >> 8); a = b; b = c; }
        }
        for (x = 0; x < GLOW_W; x++) {
            uint16_t *p = g + x; uint32_t a = p[0], b = p[0], c;
            for (y = 0; y < GLOW_H; y++) { c = y + 1 < GLOW_H ? p[(y + 1) * GLOW_W] : b; p[y * GLOW_W] = (uint16_t)((k0 * b + k1 * (a + c) + 128) >> 8); a = b; b = c; }
        }
    }
    /* it levels off, so that a page full of lamps stays red */
    for (i = 0; i < GLOW_W * GLOW_H; i++) {
        uint32_t v = (near[i] * 13u + g[i] * 5u) >> 4;
        g[i] = (uint16_t)(v ? v * 640 / (v + 640) : 0);
    }
    return 1;
}

/* The glow at the corners of the tiles, along the top of tile row my. */
static void glow_row(const work *k, uint16_t *e, int my, int cols, int rows)
{
    int fy = (int)((uint32_t)my * GLOW_H * 256 / (uint32_t)rows) - 128, x, y0, y1;
    uint32_t wy;
    if (fy < 0) fy = 0;
    if (fy > (GLOW_H - 1) * 256) fy = (GLOW_H - 1) * 256;
    y0 = fy >> 8; wy = (uint32_t)fy & 255; y1 = y0 + 1 < GLOW_H ? y0 + 1 : y0;
    for (x = 0; x <= cols; x++) {
        int fx = (int)((uint32_t)x * GLOW_W * 256 / (uint32_t)cols) - 128, x0, x1; uint32_t wx, a, b;
        if (fx < 0) fx = 0;
        if (fx > (GLOW_W - 1) * 256) fx = (GLOW_W - 1) * 256;
        x0 = fx >> 8; wx = (uint32_t)fx & 255; x1 = x0 + 1 < GLOW_W ? x0 + 1 : x0;
        a = k->glow[y0 * GLOW_W + x0] * (256 - wx) + k->glow[y0 * GLOW_W + x1] * wx;
        b = k->glow[y1 * GLOW_W + x0] * (256 - wx) + k->glow[y1 * GLOW_W + x1] * wx;
        e[x] = (uint16_t)((a * (256 - wy) + b * wy + 32768) >> 16);
    }
}

/* Lays the glow over a finished piece; a to d are its strength at the
 * corners. Like the real thing it shows against something dark and hardly
 * at all on something bright. */
static void glow_tile(piece *t, const fb_tables *f, int a, int b, int c, int d)
{
    int x, y, i;
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
        int u = 2 * x + 1, v = 2 * y + 1, g, ky, room = 0;
        int16_t *p = t->y + y * 32 + x * 2, *q = t->c + y * 16 + x;
        g = ((a * (16 - u) + b * u) * (16 - v) + (c * (16 - u) + d * u) * v + 128) >> 8;
        if (!g) continue;
        ky = (g * f->hal_y) >> 11;
        for (i = 0; i < 4; i++) {
            int16_t *o = p + (i & 1) + (i >> 1) * 16; int r = 1016 - *o;
            room += r;
            r = *o + ((ky * r) >> 11);
            *o = (int16_t)FB_MIN(r, 1016);
        }
        i = q[0] + ((((g * f->hal_cb) >> 11) * (room >> 2)) >> 11);
        q[0] = (int16_t)FB_CLAMP(i, -1023, 1016);
        i = q[8] + ((((g * f->hal_cr) >> 11) * (room >> 2)) >> 11);
        q[8] = (int16_t)FB_CLAMP(i, -1023, 1016);
    }
}

/* One finished row, and the ones up to the next if the picture has fewer
 * pieces than the copy has rows. */
static void view_out(uint8_t *q, uint32_t *sum, int w, int rows)
{
    int x;
    for (x = 0; x < w; x++) {
        uint32_t n = sum[x] >> 16, t = sum[x] & 0xFFFF;
        q[x] = n ? (uint8_t)FB_MIN(t / (n * 8), 255u) : x ? q[x - 1] : 0;
        sum[x] = 0;
    }
    for (; rows > 1; rows--, q += w) memcpy(q + w, q, (size_t)w);
}

/* Adds a row of pieces to a small copy. */
static void view_row(const work *k, view *v, int my, int cols, int rows)
{
    int half, x, c, w = v->w, h = v->h, ty, next;
    for (half = 0; half < 2; half++) {
        int by = my * 2 + half;
        ty = by * h / (rows * 2); next = (by + 1) * h / (rows * 2);
        for (x = 0; x < cols * 2; x++) v->sum[x * w / (cols * 2)] += (uint32_t)(k->dcs[half][x] * k->ql.q[0] + 1024) + 0x10000u;
        if (next > ty) view_out(v->y + ty * w, v->sum, w, next - ty);
    }
    w /= 2; h /= 2;
    ty = my * h / rows; next = (my + 1) * h / rows;
    for (c = 0; c < 2; c++) {
        for (x = 0; x < cols; x++) v->sumc[c][x * w / cols] += (uint32_t)(k->dcc[c][x] * k->qc.q[0] + 1024) + 0x10000u;
        if (next > ty) view_out(v->c[c] + ty * w, v->sumc[c], w, next - ty);
    }
}

/* --------------------------------------------------------------- grain */

static uint32_t mixed(uint32_t x) { x *= 2654435761u; x ^= x >> 15; x *= 0x85EBCA6Bu; return x ^ x >> 13; }

/* The piece of the film's grain for one tile, 16 across and 8 down. There
 * are 128 x 128 dots of it. The picture is laid with patches about as big,
 * each from a random place in there, and with ragged edges: straight ones
 * could show in a plain sky. */
static const uint32_t *grain_at(const fb_tables *t, uint32_t across, uint32_t down, uint32_t seed)
{
    uint32_t salt = seed * 2246822519u;
    uint32_t y = (down + (mixed(across + salt) & 7)) >> 4;
    uint32_t x = (across + (mixed(y - salt) & 7) + (mixed(down ^ salt) & 3)) >> 3;
    uint32_t q = mixed(y * 1024 + x + salt);
    return t->grain + ((q + down * 8) & 127) * (FB_GRAIN_DIM / 2) + (((q >> 7) + across) & 7) * 8;
}

/* ------------------------------------------------- the packed raw data */

/* The short header in front of it: the code table and the size. */
static int pack_header(work *k, uint32_t *data_at)
{
    const fb_raw *r = &k->r->raw; fb_job j; const uint8_t *p = k->w->part[FB_M_IN] + (k->io->fresh ? 0 : k->w->uncached);
    uint32_t i, n, skip = r->strip_at & 511u; int have = 0;
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = k->w->part[FB_M_IN]; j.off = r->strip_at & ~511u; j.len = 2048;
    k->io->start(k->io->ctx, &j); k->io->finish(k->io->ctx, &j);
    if (k->io->fresh) k->io->fresh(k->io->ctx, j.buf, j.len);
    if (j.got != 2048) return FB_E_READ;
    if (p[skip] != 0xFF || p[skip + 1] != 0xD8) return FB_E_DAMAGED;
    for (i = skip + 2; i + 40 < 2048; i += 2 + n) {
        uint32_t m = p[i + 1], a = i + 4;
        if (p[i] != 0xFF) return FB_E_DAMAGED;
        n = (uint32_t)p[i + 2] << 8 | p[i + 3];
        if (n < 2) return FB_E_DAMAGED;
        if (m == 0xC4) {                                /* code tables */
            uint32_t e = i + 2 + n;
            if (e > 2048) return FB_E_DAMAGED;
            while (a + 17 <= e) {
                uint32_t c = 0, q; fb_huff *h = &k->huff; static fb_huff second;
                for (q = 0; q < 16; q++) c += p[a + 1 + q];
                if (a + 17 + c > e || c > 20) return FB_E_DAMAGED;
                if (have) h = &second;
                { uint8_t bits[16], vals[20];
                  for (q = 0; q < 16; q++) bits[q] = p[a + 1 + q];
                  for (q = 0; q < c; q++) vals[q] = p[a + 17 + q];
                  if (fb_huff_build(h, bits, vals, (int)c)) return FB_E_DAMAGED; }
                /* both colors share one table on this camera */
                if (have && memcmp(h->fast, k->huff.fast, sizeof h->fast)) return FB_E_LAYOUT;
                have = 1; a += 17 + c;
            }
        } else if (m == 0xC3) {                         /* size */
            uint32_t h = (uint32_t)p[a + 1] << 8 | p[a + 2], w = (uint32_t)p[a + 3] << 8 | p[a + 4], c = p[a + 5];
            if (c != 2 || w * c != r->width || h != r->height || r->slice0 != r->slice1 || p[a] != 12) return FB_E_LAYOUT;
        } else if (m == 0xDA) {                         /* the data follows */
            uint32_t c = p[a];
            if (!have || p[a + 1 + 2 * c] != 1) return FB_E_LAYOUT;
            *data_at = r->strip_at + (i - skip) + 2 + n;
            return FB_OK;
        } else if (m == 0xD9) return FB_E_DAMAGED;
    }
    return FB_E_DAMAGED;
}

/* The sensor's covered rows along the top say what black is. */
static void black_level(const work *k, const uint16_t *rows, uint16_t black[4])
{
    const fb_raw *r = &k->r->raw;
    uint32_t sum[4] = { 0, 0, 0, 0 }, n = 0; int x, y, i, bad = 0;
    for (y = 0; y < 16; y += 2) for (x = 120; x < r->width - 16; x += 8, n++) {
        const uint16_t *a = rows + y * FB_STRIDE + x, *b = a + FB_STRIDE;
        sum[0] += a[0]; sum[1] += a[1]; sum[2] += b[0]; sum[3] += b[1];
    }
    for (i = 0; i < 4; i++) {
        black[i] = (uint16_t)((sum[i] + n / 2) / n);
        if (black[i] < 32 || black[i] > 600) bad = 1;
    }
    for (i = 1; i < 4; i++) if (black[i] > black[0] + 24 || black[i] + 24 < black[0]) bad = 1;
    if (bad) for (i = 0; i < 4; i++) black[i] = 128;
}

/* ------------------------------------------------------------ develop */

static uint32_t ratio12(uint32_t a, uint32_t b) { return b ? (a * 4096u + b / 2) / b : 4096; }

static void balance(const fb_raw *r, const fb_opts *o, const fb_tables *t, uint32_t *gr, uint32_t *gb)
{
    const uint16_t *w = r->wb;
    if (o->wb && t->wb && t->wb <= 6 && r->wb_set[t->wb - 1][1]) w = r->wb_set[t->wb - 1];
    if (!w[0] || !w[1] || !w[3]) { *gr = 8600; *gb = 6100; return; }      /* daylight, roughly */
    *gr = ratio12(w[0], (uint32_t)(w[1] + w[2] + 1) / 2); *gb = ratio12(w[3], (uint32_t)(w[1] + w[2] + 1) / 2);
    *gr = FB_CLAMP(*gr, 1024u, 32768u); *gb = FB_CLAMP(*gb, 1024u, 32768u);
}

int fb_develop(const fb_work *w, const fb_io *io, const fb_tables *t,
               const fb_opts *o, fb_result *r)
{
    static const uint8_t thr[6] = { 5, 7, 10, 16, 26, 40 };     /* ISO 100.. */
    work *k = (work *)(void *)w->part[FB_M_MISC];
    uint16_t *ring;
    fb_raw *raw = &r->raw; fb_tile *tl = &k->tile;
    uint32_t data, gr, gb, gain, lim, off, bit, end; int rc, i, y, mx, m0, m1, my, cols, rows, line, lines, half, glow = 0, grain, ev;

    memset(r, 0, sizeof *r);
    memset(k, 0, offsetof(work, clean));
    k->w = w; k->io = io; k->t = t; k->o = o; k->r = r;

    /* ---- what is it? */
    rc = fb_cr2_parse(io, w->part[FB_M_IN], w->uncached, raw);
    if (rc) return rc;
    half = raw->width / 2; lines = raw->height / 2;
    cols = raw->out_w / 16; rows = raw->out_h / 16;
    if (raw->width > FB_STRIDE - 32 || (raw->height & 1) || cols * 16 > FB_MAX_W || cols < 8 || rows < 8 ||
        raw->left < 32 || raw->left + cols * 16 + 4 > raw->width || raw->top < 34 ||
        raw->top + rows * 16 + 4 > raw->height) return FB_E_LAYOUT;
    /* so that every tile starts on a line of the processor's cache */
    ring = (uint16_t *)(void *)(w->part[FB_M_ROWS] + ((0u - raw->left * 2u) & 31));
    r->stage = 1;
    rc = pack_header(k, &data);
    if (rc) return rc;
    end = raw->strip_at + raw->strip_len;
    r->stage = 2;

    /* ---- brightness, color balance, glow */
    balance(raw, o, t, &gr, &gb);
    ev = o->ev;
    if ((o->auto_ev || (t->has_glow && !o->no_glow)) && meter_read(k, gr, gb)) {
        if (o->auto_ev) ev += meter(k);
        if (t->has_glow && !o->no_glow) glow = glow_make(k, ev);
    }
    ev = FB_CLAMP(ev, -300, 300);
    r->ev = (int16_t)(ev - o->ev);
    gain = (uint32_t)(fb_exp2f((float)ev * 0.01f) * 4096.0f + 0.5f);
    r->stage = 3;

    /* ---- where does the right half start? */
    fb_stream_open(&k->left, io, w->part[FB_M_IN], w->uncached, k->clean[0], data, 0, end);
    k->left.first[0] = k->left.first[1] = 2048u << 20;
    for (i = 0; i < lines; i++) {
        fb_line_skip(&k->left, &k->huff, half);
        if ((i & 127) == 127 && io->tick(io->ctx, 0, rows)) { fb_stream_close(&k->left); return FB_STOPPED; }
    }
    k->right.first[0] = k->left.first[0]; k->right.first[1] = k->left.first[1];
    i = k->left.b.bad || k->left.padded;
    fb_stream_tell(&k->left, &off, &bit);
    if (!fb_stream_ok(&k->left)) return FB_E_READ;
    if (i) return FB_E_DAMAGED;
    r->stage = 4;

    {   /* both streams from here on */
        uint32_t f0 = k->right.first[0], f1 = k->right.first[1];
        fb_stream_open(&k->left, io, w->part[FB_M_IN], w->uncached, k->clean[0], data, 0, end);
        k->left.first[0] = k->left.first[1] = 2048u << 20;
        fb_stream_open(&k->right, io, w->part[FB_M_IN] + 2 * FB_CHUNK, w->uncached, k->clean[1], off, bit, end);
        k->right.first[0] = f0; k->right.first[1] = f1;
    }

    /* ---- black, and the tables that take it off */
    for (i = 0; i < 4096; i++) k->chan[0][i] = (uint16_t)i;
    for (line = 0; line < 16; line++) {
        uint16_t *a = ring + (line >= 6 && line < 14 ? line - 6 : 9) * 2 * FB_STRIDE;
        fb_line(&k->left, &k->huff, a, a + FB_STRIDE, half, k->chan[0], k->chan[0], k->chan[0]);
        fb_line(&k->right, &k->huff, a + half, a + FB_STRIDE + half, half, k->chan[0], k->chan[0], k->chan[0]);
    }
    black_level(k, ring, r->black);
    lim = FB_CLAMP(FB_MIN(gr, gb), 4096u, 8192u);
    lim = (uint32_t)(((uint64_t)lim * gain) >> 12);
    fb_channel_table(k->chan[0], r->black[0], 3692, (uint32_t)(((uint64_t)gr * gain) >> 12), lim);
    fb_channel_table(k->chan[1], (r->black[1] + r->black[2] + 1) / 2, 3692, gain, gain);
    fb_channel_table(k->chan[2], r->black[3], 3692, (uint32_t)(((uint64_t)gb * gain) >> 12), lim);
    memset(ring, 0, FB_RING_ROWS * FB_STRIDE * 2);
    r->stage = 5;

    /* ---- the print's header */
    fb_quant_init(&k->ql, fb_q_luma, o->quality ? o->quality : 90, t->sharp, 1);
    fb_quant_init(&k->qc, fb_q_chroma, o->quality ? o->quality : 90, 0, 0);
    fb_codes_init(&k->code[0], &k->code[1], 0); fb_codes_init(&k->code[2], &k->code[3], 1);
    {
        uint8_t *p = out_buf(k, 0), *q; uint32_t n;
        fb_exif(p, raw, o, cols * 16, rows * 16, NULL, 0);
        q = p + FB_EXIF;
        /* a comment fills the header up to a whole number of card sectors */
        n = fb_jpeg_tables(q, &k->ql, &k->qc, cols * 16, rows * 16);
        k->head = (FB_EXIF + n + 4 + 511) & ~511u;
        i = (int)(k->head - FB_EXIF - n);
        q[0] = 0xFF; q[1] = 0xFE; q[2] = (uint8_t)((i - 2) >> 8); q[3] = (uint8_t)(i - 2);
        memset(q + 4, ' ', (size_t)(i - 4));
        fb_jpeg_tables(q + i, &k->ql, &k->qc, cols * 16, rows * 16);
        k->out.p = p + k->head; k->out.acc = 0; k->out.room = 32;
    }

    /* ---- the small copies */
    k->view[0].w = FB_THUMB_W; k->view[0].h = (rows * FB_THUMB_W / cols) & ~1;
    if (k->view[0].h > FB_THUMB_H) k->view[0].h = FB_THUMB_H;
    k->view[0].y = k->small; k->view[0].c[0] = k->small + FB_THUMB_W * FB_THUMB_H;
    k->view[0].c[1] = k->view[0].c[0] + FB_THUMB_W * FB_THUMB_H / 4;
    if (o->proof) {
        if (o->proof_w > FB_PROOF_MAX || (o->proof_w & 1) || (o->proof_h & 1)) return FB_E_MEMORY;
        k->view[1].w = o->proof_w; k->view[1].h = o->proof_h;
        k->view[1].y = o->proof; k->view[1].c[0] = o->proof + o->proof_w * o->proof_h;
        k->view[1].c[1] = k->view[1].c[0] + o->proof_w * o->proof_h / 4;
    }

    /* ---- the picture */
    tl->node = t->node; tl->tone = t->tone;
    tl->axis_d = t->axis_d; tl->axis_g = t->axis_g;
    for (i = 0; i < 5 && raw->iso > 100 << i; i++) { }
    tl->dir_thr = thr[i] << 16;
    tl->clip_two = (uint32_t)(fb_e_of(gain << 4) - 32) << 17;
    grain = t->has_grain && !o->no_grain;
    line = 16;
    rc = FB_OK;
    for (my = -1; my < rows; my++) {
        int base = raw->top + my * 16;
        if (my >= 0) {
            fb_copy((void *)((uintptr_t)ring & ~(uintptr_t)31), (void *)((uintptr_t)(ring + 16 * FB_STRIDE) & ~(uintptr_t)31), 4 * FB_STRIDE * 2);
            if (io->tick(io->ctx, my, rows)) { rc = FB_STOPPED; break; }
        }
        for (; line * 2 < base + FB_RING_ROWS; line++) {
            uint16_t *a = ring + (line * 2 - base) * FB_STRIDE;
            fb_line(&k->left, &k->huff, a, a + FB_STRIDE, half, k->chan[0], k->chan[1], k->chan[2]);
            fb_line(&k->right, &k->huff, a + half, a + FB_STRIDE + half, half, k->chan[0], k->chan[1], k->chan[2]);
            r->check = r->check * 31 + (k->left.first[0] >> 20) + (k->right.first[1] >> 20);
        }
        if (!fb_stream_ok(&k->left) || !fb_stream_ok(&k->right)) { rc = FB_E_READ; break; }

        if (glow) {
            memcpy(k->glow_edge[0], k->glow_edge[1], sizeof k->glow_edge[0]);
            glow_row(k, k->glow_edge[1], my + 1, cols, rows);
        }
        /* Sixteen pieces are rendered, then the sixteen are coded: either
         * job fits in the processor's cache by itself, both together don't. */
        for (m0 = -1; m0 < cols && !rc; m0 = m1) {
            m1 = m0 < 0 ? GROUP - 1 : FB_MIN(m0 + GROUP, cols);
            for (mx = m0; mx < m1; mx++) {
                const uint16_t *at = ring + raw->left + mx * 16; int up; piece *pc = &k->piece[mx - m0];
                /* one extra piece above and one to the left, for the edges */
                tl->gline = mx < 0 ? k->spare : k->gline + mx * 16;
                tl->cline = mx < 0 ? k->spare + 16 : k->cline + mx * 16;
                for (up = 0; up < 2; up++) {
                    fb_tile_green(tl, at + up * 8 * FB_STRIDE, up);
                    if (mx < 0 || my < 0) continue;
                    tl->y = pc->y + up * 128; tl->c = pc->c + up * 64;
                    fb_tile_render(tl, grain ? grain_at(t, (uint32_t)mx, (uint32_t)(my * 2 + up), o->seed) : k->no_grain);
                }
                if (glow && mx >= 0 && my >= 0) {
                    const uint16_t *a = k->glow_edge[0] + mx, *b = k->glow_edge[1] + mx;
                    if (a[0] | a[1] | b[0] | b[1]) glow_tile(pc, t, a[0], a[1], b[0], b[1]);
                }
            }
            if (my < 0) continue;
            for (mx = FB_MAX(m0, 0); mx < m1; mx++) {
                const piece *pc = &k->piece[mx - m0];
                for (i = 0; i < 4; i++) {
                    fb_dct(pc->y + (i & 1) * 8 + (i >> 1) * 128, &k->ql, 0);
                    fb_huffman(&k->out, &k->ql, &k->dc[0], &k->code[0], &k->code[1]);
                    k->dcs[i >> 1][mx * 2 + (i & 1)] = (int16_t)k->dc[0];
                }
                if (t->bw && !glow) fb_emit(&k->out, 0, 8);     /* two empty blocks */
                else for (i = 0; i < 2; i++) {
                    fb_dct(pc->c + i * 8, &k->qc, k->qc.q[32] >= 8);
                    fb_huffman(&k->out, &k->qc, &k->dc[1 + i], &k->code[2], &k->code[3]);
                    k->dcc[i][mx] = (int16_t)k->dc[1 + i];
                }
                if ((uint32_t)(k->out.p - out_buf(k, k->cur)) >= FB_CHUNK) {
                    send(k, FB_CHUNK);
                    if (k->write_failed) { rc = FB_E_WRITE; break; }
                }
            }
        }
        if (rc) break;
        if (my >= 0) {
            view_row(k, &k->view[0], my, cols, rows);
            if (o->proof) {
                view_row(k, &k->view[1], my, cols, rows);
                /* only whole rows, with their color */
                if (o->proof_rows) *o->proof_rows = my + 1 == rows ? o->proof_h : ((my + 1) * (o->proof_h / 2) / rows) * 2;
            }
        }
    }
    fb_stream_close(&k->left);
    if (rc) { fb_stream_close(&k->right); drain(k); return rc; }
    r->stage = 6;

    /* ---- did the numbers come out even? The raw data must end exactly
     *      where the last sample does. */
    fb_stream_need(&k->right, FB_CLEAN * 4);
    y = (int)((k->right.fill - k->right.padded) * 32 - k->right.b.pos);
    if (y < 0 || y >= 40 || k->left.b.bad || k->right.b.bad) rc = FB_E_DAMAGED;
    fb_stream_close(&k->right);

    /* ---- finish: the last bits, then the header again with the thumbnail */
    fb_finish_bits(&k->out);
    if (k->out.p > out_buf(k, k->cur)) send(k, (uint32_t)(k->out.p - out_buf(k, k->cur)));
    drain(k);
    r->bytes = k->file_off;
    if (k->write_failed) return FB_E_WRITE;
    if (!o->no_thumb) {
        int ph = k->view[0].h; uint8_t *p = out_buf(k, k->cur), *q = p + FB_EXIF; uint32_t n;
        for (y = ph; y < FB_THUMB_H; y++) memcpy(k->small + y * FB_THUMB_W, k->small + (ph - 1) * FB_THUMB_W, FB_THUMB_W);
        for (i = 0; i < 2; i++) for (y = ph / 2; y < FB_THUMB_H / 2; y++) {
            uint8_t *c = k->small + FB_THUMB_W * FB_THUMB_H + i * FB_THUMB_W * FB_THUMB_H / 4;
            memcpy(c + y * FB_THUMB_W / 2, c + (ph / 2 - 1) * FB_THUMB_W / 2, FB_THUMB_W / 2);
        }
        n = fb_thumbnail(k->small, ph, k->thumb, FB_THUMB_MAX);
        fb_exif(p, raw, o, cols * 16, rows * 16, k->thumb, n);
        n = fb_jpeg_tables(q, &k->ql, &k->qc, cols * 16, rows * 16);
        i = (int)(k->head - FB_EXIF - n);
        q[0] = 0xFF; q[1] = 0xFE; q[2] = (uint8_t)((i - 2) >> 8); q[3] = (uint8_t)(i - 2);
        memset(q + 4, ' ', (size_t)(i - 4));
        fb_jpeg_tables(q + i, &k->ql, &k->qc, cols * 16, rows * 16);
        k->file_off = 0; k->out.p = p + k->head;
        send(k, k->head);
        drain(k);                       /* should this fail, the print is as good without */
    }
    r->stage = 7;
    return rc;
}
