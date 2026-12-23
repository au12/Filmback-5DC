/*
 * exif.c - the top of the print file: what took the picture and how, and a
 * thumbnail.
 *
 * The header has a fixed size. It is written once at the start without the
 * thumbnail, and again at the end with it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"
#include "exif.h"

typedef struct { uint8_t *base, *ent, *data; int n; uint8_t *count; } list;

static void le16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void le32(uint8_t *p, uint32_t v) { le16(p, v); le16(p + 2, v >> 16); }

static void begin(list *l, uint8_t *base, uint8_t *at, int max)
{
    l->base = base; l->count = at; l->ent = at + 2; l->n = 0;
    l->data = at + 2 + 12 * max + 4;
}

static uint8_t *add(list *l, uint32_t id, uint32_t type, uint32_t count, uint32_t bytes)
{
    uint8_t *e = l->ent, *d = e + 8;
    le16(e, id); le16(e + 2, type); le32(e + 4, count); le32(e + 8, 0);
    if (bytes > 4) { d = l->data; le32(e + 8, (uint32_t)(d - l->base)); l->data += (bytes + 1) & ~1u; }
    l->ent += 12; l->n++;
    return d;
}

static void add_short(list *l, uint32_t id, uint32_t v) { le16(add(l, id, 3, 1, 2), v); }
static void add_long(list *l, uint32_t id, uint32_t v)  { le32(add(l, id, 4, 1, 4), v); }
static void add_ratio(list *l, uint32_t id, uint32_t n, uint32_t d)
{
    uint8_t *p = add(l, id, 5, 1, 8);
    le32(p, n); le32(p + 4, d);
}
static void add_text(list *l, uint32_t id, const char *s)
{
    uint32_t n = 0; uint8_t *p;
    while (s[n]) n++;
    if (!n) return;
    p = add(l, id, 2, n + 1, n + 1);
    memcpy(p, s, n + 1);
}
static uint8_t *end(list *l, uint32_t next) { le16(l->count, (uint32_t)l->n); le32(l->ent, next); return l->data; }

/* Writes FB_EXIF bytes at p: the start of the file and its EXIF part.
 * thumb may be NULL. */
void fb_exif(uint8_t *p, const fb_raw *r, const fb_opts *o, int w, int h,
             const uint8_t *thumb, uint32_t thumb_len)
{
    uint8_t *t = p + 12, *q; list l; uint8_t *exif_at;

    memset(p, 0, FB_EXIF);
    p[0] = 0xFF; p[1] = 0xD8; p[2] = 0xFF; p[3] = 0xE1;
    p[4] = (uint8_t)((FB_EXIF - 4) >> 8); p[5] = (uint8_t)(FB_EXIF - 4);
    memcpy(p + 6, "Exif\0", 6);
    memcpy(t, "II*\0\10\0\0\0", 8);

    begin(&l, t, t + 8, 12);
    if (o->note) add_text(&l, 0x10E, o->note);
    add_text(&l, 0x10F, r->make);
    add_text(&l, 0x110, r->model);
    add_short(&l, 0x112, r->orientation);
    add_ratio(&l, 0x11A, 300, 1);
    add_ratio(&l, 0x11B, 300, 1);
    add_short(&l, 0x128, 2);
    if (o->software) add_text(&l, 0x131, o->software);
    add_text(&l, 0x132, r->date);
    add_short(&l, 0x213, 1);
    {
        uint8_t *e = add(&l, 0x8769, 4, 1, 4);
        exif_at = l.data;
        le32(e, (uint32_t)(exif_at - t));
    }
    {
        list x; uint8_t *link;
        begin(&x, t, exif_at, 18);
        if (r->exp_d)  add_ratio(&x, 0x829A, r->exp_n, r->exp_d);
        if (r->fnum_d) add_ratio(&x, 0x829D, r->fnum_n, r->fnum_d);
        if (r->program) add_short(&x, 0x8822, r->program);
        if (r->iso)    add_short(&x, 0x8827, r->iso);
        memcpy(add(&x, 0x9000, 7, 4, 4), "0221", 4);
        add_text(&x, 0x9003, r->date);
        add_text(&x, 0x9004, r->date);
        memcpy(add(&x, 0x9101, 7, 4, 4), "\1\2\3\0", 4);
        if (r->bias_d) { uint8_t *e = add(&x, 0x9204, 10, 1, 8); le32(e, (uint32_t)r->bias_n); le32(e + 4, (uint32_t)r->bias_d); }
        if (r->metering) add_short(&x, 0x9207, r->metering);
        add_short(&x, 0x9209, r->flash);
        if (r->focal_d) add_ratio(&x, 0x920A, r->focal_n, r->focal_d);
        memcpy(add(&x, 0xA000, 7, 4, 4), "0100", 4);
        add_short(&x, 0xA001, 1);
        add_long(&x, 0xA002, (uint32_t)w);
        add_long(&x, 0xA003, (uint32_t)h);
        q = end(&x, 0);
        link = l.ent;
        end(&l, 0);
        if (thumb && thumb_len && (uint32_t)(q - p) + 128 + thumb_len <= FB_EXIF) {
            le32(link, (uint32_t)(q - t));
            begin(&x, t, q, 6);
            add_short(&x, 0x103, 6);
            add_ratio(&x, 0x11A, 72, 1);
            add_ratio(&x, 0x11B, 72, 1);
            add_short(&x, 0x128, 2);
            add_long(&x, 0x201, (uint32_t)(q + 2 + 72 + 4 + 16 - t));
            add_long(&x, 0x202, thumb_len);
            q = end(&x, 0);
            memcpy(q, thumb, thumb_len);
        }
    }
}

/* A small JPEG from the proof. Returns its size, 0 if it won't fit. */
uint32_t fb_thumbnail(const uint8_t *proof, int rows, uint8_t *out, uint32_t max)
{
    static fb_block ql, qc; static fb_codes c[4]; static int16_t in[8 * 16];
    int quality, my, mx, i, x, y, k; uint8_t *p;
    const uint8_t *cb = proof + FB_PROOF_W * FB_PROOF_H, *cr = cb + FB_PROOF_W * FB_PROOF_H / 4;

    fb_codes_init(&c[0], &c[1], 0); fb_codes_init(&c[2], &c[3], 1);
    for (quality = 86; quality >= 40; quality -= 14) {
        fb_out o; int dc[3] = { 0, 0, 0 };
        fb_quant_init(&ql, fb_q_luma, quality, 0, 1); fb_quant_init(&qc, fb_q_chroma, quality, 0, 0);
        out[0] = 0xFF; out[1] = 0xD8;
        p = out + 2; p += fb_jpeg_tables(p, &ql, &qc, FB_PROOF_W, rows);
        o.p = p; o.acc = 0; o.room = 32;
        for (my = 0; my < (rows + 15) / 16 && (uint32_t)(o.p - out) + 3000 < max; my++)
            for (mx = 0; mx < FB_PROOF_W / 16; mx++) for (i = 0; i < 6; i++) {
                const uint8_t *s; int st = i < 4 ? FB_PROOF_W : FB_PROOF_W / 2;
                k = i < 4 ? 0 : i - 3;
                if (i < 4) s = proof + (my * 16 + (i >> 1) * 8) * st + mx * 16 + (i & 1) * 8;
                else       s = (i == 4 ? cb : cr) + my * 8 * st + mx * 8;
                for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) in[y * 16 + x] = (int16_t)((s[y * st + x] - 128) * 8);
                fb_dct_c(in, k ? &qc : &ql, 0);
                fb_huff_c(&o, k ? &qc : &ql, &dc[k], &c[k ? 2 : 0], &c[k ? 3 : 1]);
            }
        if (my < (rows + 15) / 16) continue;
        fb_finish_bits(&o);
        return (uint32_t)(o.p - out);
    }
    return 0;
}
