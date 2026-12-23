/*
 * cr2.c - finds its way around a Canon raw file.
 *
 * A CR2 is a TIFF: lists of numbered tags that point at each other. Every
 * offset in it is checked before use, so a damaged file ends in an error
 * code and not in a wild read.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

typedef struct {
    const fb_io *io;
    uint8_t *buf; const uint8_t *view;
    uint32_t off, len;                  /* the part of the file in view   */
    int err;
} rdr;

/* What a failed read gives: as long as the longest piece anybody asks for. */
static const uint8_t none[256];

/* n bytes of the file at off. Valid until the next call. */
static const uint8_t *get(rdr *r, uint32_t off, uint32_t n)
{
    fb_job j;
    if (off >= r->off && n <= r->len && off - r->off <= r->len - n) return r->view + (off - r->off);
    if (n > sizeof none || off > 0x7FFFFFFFu) { r->err = FB_E_NOTRAW; return none; }
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = r->buf; j.off = off & ~511u; j.len = FB_CHUNK;
    r->io->start(r->io->ctx, &j); r->io->finish(r->io->ctx, &j);
    if (r->io->fresh) r->io->fresh(r->io->ctx, r->buf, FB_CHUNK);
    r->off = j.off; r->len = j.got > 0 ? (uint32_t)j.got : 0;
    if (j.got < 0) { r->err = FB_E_READ; r->len = 0; return none; }
    if (off - r->off + n > r->len) { if (!r->err) r->err = FB_E_DAMAGED; return none; }
    return r->view + (off - r->off);
}

static uint32_t u16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p + 2) << 16; }

typedef struct { uint32_t type, count, value, at; } tag;

/* Looks one tag up in the list at off. at: where its data is. */
static int find(rdr *r, uint32_t off, uint32_t id, tag *t)
{
    static const uint8_t size[13] = { 0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8 };
    uint32_t n, i, e;
    if (!off) return 0;
    n = u16(get(r, off, 2));
    if (r->err || n > 200) return 0;
    for (i = 0; i < n; i++) {
        const uint8_t *p = get(r, off + 2 + 12 * i, 12);
        if (r->err) return 0;
        if (u16(p) != id) continue;
        t->type = u16(p + 2); t->count = u32(p + 4); t->value = u32(p + 8);
        e = t->type < 13 ? size[t->type] : 0;
        if (!e || t->count > 0x4000000u) return 0;
        if (t->type == 3 && t->count < 2) t->value &= 0xFFFF;
        if ((t->type == 1 || t->type == 7) && t->count < 2) t->value &= 0xFF;
        t->at = e * t->count <= 4 ? off + 2 + 12 * i + 8 : t->value;
        return 1;
    }
    return 0;
}

static uint32_t next_list(rdr *r, uint32_t off)
{
    uint32_t n = off ? u16(get(r, off, 2)) : 0;
    if (!off || r->err || n > 200) return 0;
    n = u32(get(r, off + 2 + 12 * n, 4));
    return r->err ? 0 : n;
}

static void text(rdr *r, uint32_t list, uint32_t id, char *out, uint32_t max)
{
    tag t; uint32_t i, n; const uint8_t *p;
    out[0] = 0;
    if (!find(r, list, id, &t) || t.type != 2) return;
    n = FB_MIN(t.count, max - 1);
    p = get(r, t.at, n);
    if (r->err) return;
    for (i = 0; i < n && p[i]; i++) out[i] = p[i] >= 32 && p[i] < 127 ? (char)p[i] : ' ';
    out[i] = 0;
}

static void ratio(rdr *r, uint32_t list, uint32_t id, uint32_t *n, uint32_t *d)
{
    tag t; const uint8_t *p;
    *n = 0; *d = 0;
    if (!find(r, list, id, &t) || (t.type != 5 && t.type != 10)) return;
    p = get(r, t.at, 8);
    if (!r->err) { *n = u32(p); *d = u32(p + 4); }
}

static int has(const char *s, const char *w)
{
    for (; *s; s++) {
        const char *a = s, *b = w;
        while (*b && *a == *b) a++, b++;
        if (!*b) return 1;
    }
    return 0;
}

int fb_cr2_parse(const fb_io *io, uint8_t *buf, uint32_t uncached, fb_raw *r)
{
    rdr f; tag t, c; const uint8_t *p; uint32_t ifd0, ifd2, ifd3, exif = 0, maker = 0, i;

    memset(r, 0, sizeof *r);
    memset(&f, 0, sizeof f);
    f.io = io; f.buf = buf; f.view = buf + (io->fresh ? 0 : uncached);

    p = get(&f, 0, 16);
    if (f.err) return f.err == FB_E_READ ? FB_E_READ : FB_E_NOTRAW;
    if (p[0] != 'I' || p[1] != 'I' || u16(p + 2) != 42 || p[8] != 'C' || p[9] != 'R') return FB_E_NOTRAW;
    ifd0 = u32(p + 4); ifd3 = u32(p + 12);

    text(&f, ifd0, 0x10F, r->make, sizeof r->make);
    text(&f, ifd0, 0x110, r->model, sizeof r->model);
    text(&f, ifd0, 0x132, r->date, sizeof r->date);
    if (find(&f, ifd0, 0x112, &t)) r->orientation = (uint16_t)t.value;
    if (r->orientation < 1 || r->orientation > 8) r->orientation = 1;
    if (find(&f, ifd0, 0x8769, &t)) exif = t.value;
    if (f.err) return f.err;

    /* None of this matters enough to give a picture up for. */
    if (exif) {
        ratio(&f, exif, 0x829A, &r->exp_n, &r->exp_d);
        ratio(&f, exif, 0x829D, &r->fnum_n, &r->fnum_d);
        ratio(&f, exif, 0x920A, &r->focal_n, &r->focal_d);
        ratio(&f, exif, 0x9204, (uint32_t *)&r->bias_n, (uint32_t *)&r->bias_d);
        if (find(&f, exif, 0x8827, &t)) r->iso = (uint16_t)t.value;
        if (find(&f, exif, 0x8822, &t)) r->program = (uint16_t)t.value;
        if (find(&f, exif, 0x9207, &t)) r->metering = (uint16_t)t.value;
        if (find(&f, exif, 0x9209, &t)) r->flash = (uint16_t)t.value;
        if (find(&f, exif, 0x927C, &t)) maker = t.at;
        if (f.err == FB_E_DAMAGED) f.err = 0;
    }

    /* the raw data itself */
    if (!ifd3) return FB_E_LAYOUT;
    if (!find(&f, ifd3, 0x111, &t) || !find(&f, ifd3, 0x117, &c)) return f.err ? f.err : FB_E_LAYOUT;
    r->strip_at = t.value; r->strip_len = c.value;
    if (find(&f, ifd3, 0xC640, &t) && t.count == 3) {
        p = get(&f, t.at, 6);
        if (f.err) return f.err;
        if (u16(p) != 1) return FB_E_LAYOUT;
        r->slice0 = (uint16_t)u16(p + 2); r->slice1 = (uint16_t)u16(p + 4);
    } else return f.err ? f.err : FB_E_LAYOUT;

    /* size and crop, color balance */
    r->width = (uint16_t)(r->slice0 + r->slice1);
    if (maker && find(&f, maker, 0xE0, &t) && t.count >= 9) {
        uint32_t w, h, x0, y0, x1, y1;
        p = get(&f, t.at, 18);
        w = u16(p + 2); h = u16(p + 4); x0 = u16(p + 10); y0 = u16(p + 12); x1 = u16(p + 14); y1 = u16(p + 16);
        if (!f.err && w == r->width && x0 < x1 && y0 < y1 && x1 < w && y1 < h) {
            r->height = (uint16_t)h; r->left = (uint16_t)(x0 & ~1u); r->top = (uint16_t)(y0 & ~1u);
            r->out_w = (uint16_t)(x1 + 1 - x0); r->out_h = (uint16_t)(y1 + 1 - y0);
        }
    }
    if (maker && find(&f, maker, 0x4001, &t) && t.count > 100 && t.type == 3) {
        uint32_t at = t.count == 582 ? 25 : t.count == 653 ? 34 : 63;
        p = get(&f, t.at, FB_MIN(t.count * 2, 240u));
        if (!f.err) {
            for (i = 0; i < 4; i++) r->wb[i] = (uint16_t)u16(p + 2 * (at + i));
            /* The camera's presets sit further on, each with its color
             * temperature after it: daylight's tells whether this is it. */
            if (at == 63 && t.count >= 120 && u16(p + 2 * 82) > 4800 && u16(p + 2 * 82) < 5600) {
                static const uint8_t set[6] = { 78, 83, 88, 93, 98, 108 };
                int k;
                for (k = 0; k < 6; k++) for (i = 0; i < 4; i++) r->wb_set[k][i] = (uint16_t)u16(p + 2 * (set[k] + i));
            }
        }
    }
    if (f.err == FB_E_DAMAGED) f.err = 0;
    if (!r->height && r->width == 4476 && has(r->model, "EOS 5D")) {
        r->height = 2954; r->left = 100; r->top = 38; r->out_w = 4368; r->out_h = 2912;
    }
    if (!r->height) return FB_E_LAYOUT;

    /* the small picture for metering: third list in the file */
    ifd2 = next_list(&f, next_list(&f, ifd0));
    if (ifd2 && find(&f, ifd2, 0x111, &t) && find(&f, ifd2, 0x117, &c)) {
        tag w, h;
        if (find(&f, ifd2, 0x100, &w) && find(&f, ifd2, 0x101, &h) && w.value >= 64 && h.value >= 64 &&
            w.value <= 512 && h.value <= 512 && c.value == w.value * h.value * 3) {
            r->small_at = t.value; r->small_w = (uint16_t)w.value; r->small_h = (uint16_t)h.value;
        }
    }
    return f.err == FB_E_READ ? FB_E_READ : FB_OK;
}

int fb_raw_info(const fb_io *io, uint8_t *scratch, uint32_t uncached, fb_raw *r)
{
    return fb_cr2_parse(io, scratch, uncached, r);
}
