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
#define MAX_MCU (FB_MAX_W / 16 + 1)
#define GROUP 64                        /* pieces rendered before any is coded */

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
    uint32_t  no_grain[64];
    uint16_t  grain[2][3][MAX_MCU];     /* for each half and layer: where a tile's grain begins */
    int       grainy, shines[3];        /* is there any? and any glow along each of these lines? */
    fb_clean  clean_up;
    int16_t   dcs[2][MAX_MCU * 2], dcc[2][MAX_MCU];
    int16_t   shine[3][MAX_MCU * 2 + 3];                /* the glow along the lines between the tiles */
    uint32_t  cross[MAX_MCU * 2 + 3];
    uint8_t   glow[FB_GLOW_W * FB_GLOW_H];
    view      view[3];                  /* for the print's header; two for the screen */
    uint8_t   small[FB_THUMB_W * FB_THUMB_H * 3 / 2];
    uint8_t   thumb[FB_THUMB_MAX];

    const fb_work *w; const fb_io *io; const fb_tables *t; const fb_opts *o; fb_result *r;
    fb_stamp  stamp; int stamped;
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
uint32_t fb_small_light(int v)
{
    static const uint8_t  at[12] = { 0, 20, 40, 60, 82, 105, 128, 150, 176, 200, 225, 255 };
    static const uint16_t is[12] = { 0, 1606, 3015, 4457, 6291, 8454, 12124, 17039, 24576, 34734, 47186, 65535 };
    int i = 0;
    while (i < 10 && v >= at[i + 1]) i++;
    return is[i] + (uint32_t)((is[i + 1] - is[i]) * (v - at[i])) / (uint32_t)(at[i + 1] - at[i]);
}

/* Reads the small picture. Counts how bright it is, for fb_meter(), and leaves
 * its light for the glow in k->glow. Returns 0 if there is none to read. */
static int meter_read(work *k, uint32_t gr, uint32_t gb, uint32_t hist[64])
{
    const fb_raw *r = &k->r->raw; uint32_t x, y, c, i, off, row = (uint32_t)r->small_w * 3;
    uint32_t *lin = k->clean[0], *red = lin + 768; fb_job j; const uint8_t *p = k->w->part[FB_M_IN] + (k->io->fresh ? 0 : k->w->uncached);
    uint32_t lim = FB_CLAMP(FB_MIN(gr, gb), 4096u, 8192u) << 4;
    if (!r->small_at || r->small_w != FB_GLOW_W || r->small_h != FB_GLOW_H) return 0;
    /* light times weight in the gray, for each color; and then for the glow,
     * which exposes the film's red layer: so 7/4 of the red less 3/4 of the
     * green, since a good part of a green light gets through a sensor's red */
    for (c = 0; c < 3; c++) for (x = 0; x < 256; x++) {
        uint32_t l = fb_small_light((int)x), g = c == 0 ? gr : c == 1 ? 4096 : gb;
        l = ((l >> 2) * (g >> 2)) >> 8;                         /* white balanced */
        lin[c * 256 + x] = (l * (c == 0 ? 64u : c == 1 ? 166u : 26u)) >> 10;   /* / 4 pixels */
        if (c < 2) red[c * 256 + x] = (FB_MIN(l, lim) * (c == 0 ? 7u : 3u)) >> 2;
    }
    memset(hist, 0, 64 * 4);
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = k->w->part[FB_M_IN];
    for (y = 0; y < FB_GLOW_H; y += 2) {
        off = r->small_at + y * row;
        if (off < j.off || off + 2 * row > j.off + j.len) {
            j.off = off & ~511u; j.len = 4 * FB_CHUNK; j.got = 0;
            if (j.off + j.len > r->small_at + FB_GLOW_H * row) j.len = r->small_at + FB_GLOW_H * row - j.off;
            k->io->start(k->io->ctx, &j); k->io->finish(k->io->ctx, &j);
            if (k->io->fresh) k->io->fresh(k->io->ctx, j.buf, j.len);
            if (j.got != (int32_t)j.len) return 0;
        }
        for (x = 0; x < FB_GLOW_W; x += 2) {
            const uint8_t *a = p + (off - j.off) + x * 3; uint32_t s = 0; uint8_t *to = k->glow + y * FB_GLOW_W + x;
            for (i = 0; i < 4; i++) {
                const uint8_t *q = a + (i & 1) * 3 + (i >> 1) * row;
                s += lin[q[0]] + lin[256 + q[1]] + lin[512 + q[2]];
                if (k->t->has_glow) to[(i & 1) + (i >> 1) * FB_GLOW_W] = fb_glow_cell((uint32_t)FB_MAX((int)red[q[0]] - (int)red[256 + q[1]], 0), q[0] >= 250);
            }
            /* the edges don't count, the center counts double */
            if (y >= 8 && y < FB_GLOW_H - 8 && x >= 12 && x < FB_GLOW_W - 12)
                hist[fb_e_of(s) >> 5] += x > 96 && x < 288 && y > 64 && y < 200 ? 2 : 1;
        }
    }
    return 1;
}

/* How much lighter or darker to print, in 1/100 stop: moves the picture's
 * middle part of the way to middle gray, and never blows out highlights. */
int fb_meter(const uint32_t hist[64])
{
    uint32_t n = 0, s = 0; int i, mid, high, want, room;
    for (i = 0; i < 64; i++) n += hist[i];
    for (i = 0; i < 63 && s + hist[i] < n / 2; i++) s += hist[i];
    mid = i * 32 + 16;
    for (; i < 63 && s + hist[i] < n - n / 50; i++) s += hist[i];
    high = i * 32 + 16;
    want = (864 - mid) * 100 / FB_E_STOP * 55 / 100;     /* 864: middle gray */
    room = (1420 - high) * 100 / FB_E_STOP;
    if (want > 0 && want > room) want = room > 0 ? room : 0;
    return FB_CLAMP(want, -70, 120);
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

/* Adds n averages to a row of w sums. Which one goes where is counted, not
 * divided: this runs for every piece, and dividing is slow. */
static void view_add(uint32_t *sum, int w, const int16_t *dc, int n, int q)
{
    int x, at = 0, over = 0;
    for (x = 0; x < n; x++) {
        sum[at] += (uint32_t)(dc[x] * q + 1024) + 0x10000u;
        for (over += w; over >= n; over -= n) at++;
    }
}

/* Adds a row of pieces to a small copy. */
static void view_row(const work *k, view *v, int my, int cols, int rows)
{
    int half, c, w = v->w, h = v->h, ty, next;
    for (half = 0; half < 2; half++) {
        int by = my * 2 + half;
        ty = by * h / (rows * 2); next = (by + 1) * h / (rows * 2);
        view_add(v->sum, w, k->dcs[half], cols * 2, k->ql.q[0]);
        if (next > ty) view_out(v->y + ty * w, v->sum, w, next - ty);
    }
    w /= 2; h /= 2;
    ty = my * h / rows; next = (my + 1) * h / rows;
    for (c = 0; c < 2; c++) {
        view_add(v->sumc[c], w, k->dcc[c], cols, k->qc.q[0]);
        if (next > ty) view_out(v->c[c] + ty * w, v->sumc[c], w, next - ty);
    }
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

/* The sensor's covered rows along the top say what black is. Returns how
 * much they vary, in 1/16ths of a step. */
static uint32_t black_level(const work *k, const uint16_t *rows, uint16_t black[4])
{
    const fb_raw *r = &k->r->raw;
    uint32_t sum[4] = { 0, 0, 0, 0 }, n = 0, var = 0; int x, y, i, bad = 0;
    for (y = 0; y < 16; y += 2) for (x = 120; x < r->width - 16; x += 8, n++) {
        const uint16_t *a = rows + y * FB_STRIDE + x, *b = a + FB_STRIDE;
        sum[0] += a[0]; sum[1] += a[1]; sum[2] += b[0]; sum[3] += b[1];
        /* two of the same color, side by side; a hot one counts as no more than it has to */
        i = FB_CLAMP((int)a[0] - (int)a[2], -96, 96); var += (uint32_t)(i * i);
        i = FB_CLAMP((int)b[1] - (int)b[3], -96, 96); var += (uint32_t)(i * i);
    }
    for (i = 0; i < 4; i++) {
        black[i] = (uint16_t)((sum[i] + n / 2) / n);
        if (black[i] < 32 || black[i] > 600) bad = 1;
    }
    for (i = 1; i < 4; i++) if (black[i] > black[0] + 24 || black[i] + 24 < black[0]) bad = 1;
    if (bad) for (i = 0; i < 4; i++) black[i] = 128;
    /* the square root of 256 times half the difference's square */
    var = (uint32_t)(((uint64_t)var * 64) / n);
    for (n = 16; n * n < var && n < 1536; n++) { }
    return n;
}

/* ------------------------------------------------- a row of the picture */

/* Raw samples to finished pieces, from m0 up to m1. Row -1 and piece -1 are
 * only made for what they leave to their neighbors. raw: where the row's
 * first piece begins. */
static FB_RENDER void render_pieces(work *k, uint16_t *raw, int my, int m0, int m1)
{
    fb_tile *tl = &k->tile; const fb_tables *t = k->t; piece *pc = k->piece; int mx, up;
    for (mx = m0; mx < m1; mx++, pc++) {
        uint16_t *at = raw + mx * 16;
        tl->gline = mx < 0 ? k->spare : k->gline + mx * 16;
        tl->cline = mx < 0 ? k->spare + 16 : k->cline + mx * 16;
        fb_spots(at + 2 * FB_STRIDE + 4, &k->clean_up);     /* a little ahead: green looks at its neighbors */
        for (up = 0; up < 2; up++) {
            fb_tile_green(tl, at + up * 8 * FB_STRIDE, up);
            if (k->shines[up] | k->shines[up + 1]) fb_glow_tile(tl, up, t, k->shine[up] + 2 * mx + 2, k->shine[up + 1] + 2 * mx + 2);
            fb_calm(tl, up, &k->clean_up);
            if (mx < 0 || my < 0) continue;
            tl->y = pc->y + up * 128; tl->c = pc->c + up * 64;
            if (k->grainy) fb_tile_render(tl, t->grain[0] + k->grain[up][0][mx], t->grain[0] + k->grain[up][1][mx], t->tint + k->grain[up][2][mx]);
            else fb_tile_render(tl, k->no_grain, k->no_grain + 7 * 4, k->no_grain);
        }
    }
}

/* And into the file. first: which piece lies at the front of k->piece. */
static FB_PRINT int code_pieces(work *k, int m0, int m1, int first)
{
    const piece *pc = k->piece + (m0 - first); const uint8_t *full = out_buf(k, k->cur) + FB_CHUNK; int mx, i;
    for (mx = m0; mx < m1; mx++, pc++) {
        for (i = 0; i < 4; i++) {
            fb_dct(pc->y + (i & 1) * 8 + (i >> 1) * 128, &k->ql, 0);
            fb_huffman(&k->out, &k->ql, &k->dc[0], &k->code[0], &k->code[1]);
            k->dcs[i >> 1][mx * 2 + (i & 1)] = (int16_t)k->dc[0];
        }
        if (k->t->bw) fb_emit(&k->out, 0, 8);           /* two empty blocks */
        else for (i = 0; i < 2; i++) {
            fb_dct(pc->c + i * 8, &k->qc, k->qc.q[32] >= 8);
            fb_huffman(&k->out, &k->qc, &k->dc[1 + i], &k->code[2], &k->code[3]);
            k->dcc[i][mx] = (int16_t)k->dc[1 + i];
        }
        if (k->out.p >= full) {
            send(k, FB_CHUNK);
            if (k->write_failed) return FB_E_WRITE;
            full = out_buf(k, k->cur) + FB_CHUNK;
        }
    }
    return FB_OK;
}

/* ------------------------------------------------------------ develop */

static uint32_t ratio12(uint32_t a, uint32_t b) { return b ? (a * 4096u + b / 2) / b : 4096; }

void fb_balance(const fb_raw *r, const fb_opts *o, const fb_tables *t, uint32_t *gr, uint32_t *gb)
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
    uint32_t data, gr, gb, gain, lim, off, bit, end; int rc, i, y, m0, m1, my, cols, rows, line, lines, half, glow = 0, ev, noise; uint32_t hist[64];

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
    fb_balance(raw, o, t, &gr, &gb);
    ev = o->ev;
    if (o->auto_ev || (t->has_glow && !o->no_glow)) glow = meter_read(k, gr, gb, hist);
    if (o->auto_ev && glow) ev += fb_meter(hist);
    ev = FB_CLAMP(ev, -300, 300);
    r->ev = (int16_t)(ev - o->ev);
    gain = (uint32_t)(fb_exp2f((float)ev * 0.01f) * 4096.0f + 0.5f);
    glow = glow && t->has_glow && !o->no_glow && fb_glow_make(t, k->glow, gain, w->part[FB_M_ROWS], k->clean);
    if (glow) fb_glow_cross(k->cross, cols);
    k->stamped = o->stamp && fb_stamp_make(&k->stamp, o->stamp, raw->date, cols * 16, rows * 16, k->clean);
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
    noise = (int)black_level(k, ring, r->black);
    lim = FB_CLAMP(FB_MIN(gr, gb), 4096u, 8192u);
    lim = (uint32_t)(((uint64_t)lim * gain) >> 12);
    fb_channel_table(k->chan[0], r->black[0], 3692, (uint32_t)(((uint64_t)gr * gain) >> 12), lim);
    fb_channel_table(k->chan[1], (r->black[1] + r->black[2] + 1) / 2, 3692, gain, gain);
    fb_channel_table(k->chan[2], r->black[3], 3692, (uint32_t)(((uint64_t)gb * gain) >> 12), lim);
    memset(ring, 0, FB_RING_ROWS * FB_STRIDE * 2);
    fb_clean_for(&k->clean_up, raw, t->tone, 3692 - r->black[1], (uint32_t)noise, gain, gr, gb);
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
    for (i = 1; i < 3; i++) {
        uint8_t *q = i == 1 ? o->proof : o->large; int w = i == 1 ? o->proof_w : o->large_w, h = i == 1 ? o->proof_h : o->large_h;
        if (!q) continue;
        if (w > FB_PROOF_MAX || (w & 1) || (h & 1)) return FB_E_MEMORY;
        k->view[i].w = w; k->view[i].h = h;
        k->view[i].y = q; k->view[i].c[0] = q + w * h; k->view[i].c[1] = q + w * h * 5 / 4;
    }

    /* ---- the picture */
    k->grainy = t->has_grain && !o->no_grain;
    tl->node = t->node; tl->tone = t->tone - (k->grainy ? 256 : 0);     /* two layers of 64, doubled */
    tl->axis_d = t->axis_d; tl->axis_g = t->axis_g;
    for (i = 0; i < 5 && raw->iso > 100 << i; i++) { }
    tl->dir_thr = thr[i] << 16;
    tl->clip_two = (uint32_t)(fb_e_of(gain << 4) - 32) << 17;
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
            if (k->stamped) for (i = 0; i < 2; i++) fb_stamp_row(&k->stamp, a + raw->left + i * FB_STRIDE, line * 2 + i - raw->top, i, t->lit);
            r->check = r->check * 31 + (k->left.first[0] >> 20) + (k->right.first[1] >> 20);
        }
        if (!fb_stream_ok(&k->left) || !fb_stream_ok(&k->right)) { rc = FB_E_READ; break; }

        for (i = 0; i < 2; i++) {
            if (glow) {                 /* two dots farther on, as is what green makes */
                if (my < 0 && !i) k->shines[2] = fb_glow_line(k->glow, k->shine[2], k->cross, cols, -14, rows);
                if (!i) { memcpy(k->shine[0], k->shine[2], sizeof k->shine[0]); k->shines[0] = k->shines[2]; }
                k->shines[i + 1] = fb_glow_line(k->glow, k->shine[i + 1], k->cross, cols, my * 16 + i * 8 + 10, rows);
            }
            if (k->grainy && my >= 0) fb_grain_row((uint32_t)(my * 2 + i), o->seed, cols, k->grain[i][0], k->grain[i][1], k->grain[i][2]);
        }
        /* Many pieces are rendered, then all of them are coded: either job
         * fits in the processor's cache by itself, both together don't. */
        for (m0 = -1; m0 < cols && !rc; m0 = m1) {
            m1 = FB_MIN(m0 + GROUP, cols);
            render_pieces(k, ring + raw->left, my, m0, m1);
            if (my >= 0) rc = code_pieces(k, FB_MAX(m0, 0), m1, m0);
        }
        if (rc) break;
        if (my >= 0) {
            view_row(k, &k->view[0], my, cols, rows);
            if (o->proof) {
                view_row(k, &k->view[1], my, cols, rows);
                /* only whole rows, with their color */
                if (o->proof_rows) *o->proof_rows = my + 1 == rows ? o->proof_h : ((my + 1) * (o->proof_h / 2) / rows) * 2;
            }
            if (o->large) view_row(k, &k->view[2], my, cols, rows);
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
        n = fb_thumbnail(k->small, ph, k->code, k->thumb, FB_THUMB_MAX);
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
