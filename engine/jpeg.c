/*
 * jpeg.c - writes the print.
 *
 * An ordinary baseline JPEG, 4:2:0. Two things are less ordinary:
 *
 * Sharpening costs nothing here. The transform turns a block into fine and
 * coarse detail, and each kind is multiplied by a number on its way into
 * the file anyway; making the numbers for fine detail a little larger
 * sharpens the picture.
 *
 * The transform keeps a list of the values that aren't zero, one bit each,
 * so that the coder can jump from one to the next.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"
#include "exif.h"

const uint8_t fb_zigzag[64] = {         /* place in the file -> place in the block */
     0,  1,  8, 16,  9,  2,  3, 10, 17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

const uint8_t fb_q_luma[64] = {
    16, 11, 10, 16,  24,  40,  51,  61, 12, 12, 14, 19,  26,  58,  60,  55,
    14, 13, 16, 24,  40,  57,  69,  56, 14, 17, 22, 29,  51,  87,  80,  62,
    18, 22, 37, 56,  68, 109, 103,  77, 24, 35, 55, 64,  81, 104, 113,  92,
    49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103,  99 };
const uint8_t fb_q_chroma[64] = {
    17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99 };

/* How much sharpening each fineness gets, in 1/256ths at full strength:
 * most in the middle, less for the very finest, which is mostly grain. */
static const uint16_t sharp_at[15] = { 0, 14, 40, 78, 122, 164, 198, 220, 230, 226, 212, 190, 166, 142, 120 };

void fb_quant_init(fb_block *b, const uint8_t base[64], int quality, int sharp, int is_luma)
{
    int i, s; uint8_t place[64]; uint32_t r[64];
    quality = FB_CLAMP(quality, 1, 100);
    s = quality < 50 ? 5000 / quality : 200 - 2 * quality;
    for (i = 0; i < 64; i++) place[fb_zigzag[i]] = (uint8_t)i;
    for (i = 0; i < 64; i++) {
        int v = FB_CLAMP((base[i] * s + 50) / 100, 1, 255);
        int gain = 256 + (is_luma ? sharp_at[(i >> 3) + (i & 7)] * sharp / 100 : 0);
        b->q[i] = (uint8_t)v;
        /* columns 0 and 4 come out of the transform four times as large */
        r[i] = (uint32_t)FB_MIN((((i & 3) ? 16384 : 4096) * gain / v + 128) >> 8, 32767);
        b->zpos[i] = place[i];
    }
    for (i = 0; i < 32; i++) b->recip[i] = r[(i >> 3) * 16 + (i & 7)] | r[(i >> 3) * 16 + 8 + (i & 7)] << 16;
}

#define C1 22725                        /* sqrt(2) cos(k pi / 16) x 2^14 */
#define C2 21407
#define C3 19266
#define C5 12873
#define C6 8867
#define C7 4520
#define L(w) ((int32_t)(int16_t)(w))
#define H(w) ((int32_t)(w) >> 16)

/*
 * Turns an 8 x 8 piece of the picture into its coarse and fine parts and
 * divides each by its step.
 *
 * Down the columns first, two at a time: a word holds two neighbours, and
 * adding two words adds both. After the first pass a value is 4 sqrt(2)
 * times what it stands for, which uses all 16 bits there are.
 */
void fb_dct_c(const int16_t *in, fb_block *b, int quiet)
{
    int i, k;
    for (i = 0; i < 4; i++) {
        const uint32_t *p = (const uint32_t *)(const void *)in + i; int16_t *t = b->tmp + i * 4;
        uint32_t s0 = p[0] + p[56], d0 = p[0] - p[56], s1 = p[8] + p[48], d1 = p[8] - p[48];
        uint32_t s2 = p[16] + p[40], d2 = p[16] - p[40], s3 = p[24] + p[32], d3 = p[24] - p[32];
        uint32_t e0 = s0 + s3, e3 = s0 - s3, e1 = s1 + s2, e2 = s1 - s2, n1 = 0 - d1, n2 = 0 - e2;
        uint32_t o0 = e0 + e1, o4 = e0 - e1;
#define PUT(v, lo, hi) t[((v) >> 1) * 16 + ((v) & 1)] = (int16_t)(lo); t[((v) >> 1) * 16 + ((v) & 1) + 2] = (int16_t)(hi)
        PUT(0, (int32_t)(o0 << 16) >> 17, (int32_t)o0 >> 17);
        PUT(4, (int32_t)(o4 << 16) >> 17, (int32_t)o4 >> 17);
#define SUM2(X, a, ca, c, cc) ((ca) * X(a) + (cc) * X(c))
#define SUM4(X, ca, cb, x1, cc, cd) ((ca) * X(d0) + (cb) * X(x1) + (cc) * X(d2) + (cd) * X(d3))
        PUT(2, SUM2(L, e3, C2, e2, C6) >> 15, SUM2(H, e3, C2, e2, C6) >> 15);
        PUT(6, SUM2(L, e3, C6, n2, C2) >> 15, SUM2(H, e3, C6, n2, C2) >> 15);
        PUT(1, SUM4(L, C1, C3, d1,  C5,  C7) >> 15, SUM4(H, C1, C3, d1,  C5,  C7) >> 15);
        PUT(3, SUM4(L, C3, C7, n1, -C1, -C5) >> 15, SUM4(H, C3, C7, n1, -C1, -C5) >> 15);
        PUT(5, SUM4(L, C5, C1, n1,  C7,  C3) >> 15, SUM4(H, C5, C1, n1,  C7,  C3) >> 15);
        PUT(7, SUM4(L, C7, C5, n1,  C3, -C1) >> 15, SUM4(H, C7, C5, n1,  C3, -C1) >> 15);
    }

    b->mask[0] = b->mask[1] = 0;
    for (i = 0; i < 4; i++) {           /* rows, two at a time */
        const uint32_t *p = (const uint32_t *)(const void *)b->tmp + i * 8; int32_t z[2][8];
        if (quiet && i >= 2) {          /* everything within 64 of zero? */
            uint32_t any = 0;
            for (k = 0; k < 8; k++) any |= p[k] + 0x00400040u;
            if (!(any & 0xFF80FF80u)) continue;
        }
        {
        uint32_t s0 = p[0] + p[7], d0 = p[0] - p[7], s1 = p[1] + p[6], d1 = p[1] - p[6];
        uint32_t s2 = p[2] + p[5], d2 = p[2] - p[5], s3 = p[3] + p[4], d3 = p[3] - p[4];
        uint32_t e0 = s0 + s3, e3 = s0 - s3, e1 = s1 + s2, e2 = s1 - s2, n1 = 0 - d1, n2 = 0 - e2;
        uint32_t o0 = e0 + e1, o4 = e0 - e1;
        z[0][0] = L(o0); z[1][0] = H(o0); z[0][4] = L(o4); z[1][4] = H(o4);
        z[0][2] = SUM2(L, e3, C2, e2, C6); z[1][2] = SUM2(H, e3, C2, e2, C6);
        z[0][6] = SUM2(L, e3, C6, n2, C2); z[1][6] = SUM2(H, e3, C6, n2, C2);
        z[0][1] = SUM4(L, C1, C3, d1,  C5,  C7); z[1][1] = SUM4(H, C1, C3, d1,  C5,  C7);
        z[0][3] = SUM4(L, C3, C7, n1, -C1, -C5); z[1][3] = SUM4(H, C3, C7, n1, -C1, -C5);
        z[0][5] = SUM4(L, C5, C1, n1,  C7,  C3); z[1][5] = SUM4(H, C5, C1, n1,  C7,  C3);
        z[0][7] = SUM4(L, C7, C5, n1,  C3, -C1); z[1][7] = SUM4(H, C7, C5, n1,  C3, -C1);
        for (k = 0; k < 16; k++) {
            int u = k & 7, half = k >> 3, n = i * 16 + k, v;
            int32_t r = half ? H(b->recip[i * 8 + u]) : L(b->recip[i * 8 + u]);
            v = (u & 3) ? (int32_t)(((int64_t)z[half][u] * r) >> 16) : z[half][u] * r;
            v = (v + 65536) >> 17;
            if (v) {
                int at = b->zpos[n];
                b->coef[at] = (int16_t)v;
                b->mask[at >> 5] |= 0x80000000u >> (at & 31);
            }
        }
        }
    }
}
#undef L
#undef H

/* -------------------------------------------------------------- coding */

static const uint8_t dc_bits[2][16] = { { 0,1,5,1,1,1,1,1,1 }, { 0,3,1,1,1,1,1,1,1,1,1 } };
static const uint8_t dc_vals[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
static const uint8_t ac_bits[2][16] = { { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d }, { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77 } };
static const uint8_t ac_vals[2][162] = { {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,
    0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,
    0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,
    0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa }, {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,
    0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,
    0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,
    0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa } };

static void codes(fb_codes *c, const uint8_t *bits, const uint8_t *vals)
{
    uint32_t code = 0; int l, i, k = 0, run, v;
    memset(c, 0, sizeof *c);
    for (l = 1; l <= 16; l++, code <<= 1)
        for (i = 0; i < bits[l - 1]; i++) {
            /* The entry also counts the value bits that follow the code. */
            uint32_t v = vals[k++], s = v & 15;
            c->code[v] = (code++ << s) << 5 | ((uint32_t)l + s);
        }
    for (run = 0; run < 16; run++) for (v = -8; v < 8; v++) {
        int a = v < 0 ? -v : v, s = 0;
        while (a >> s) s++;
        c->small[(v + 8) * 16 + run] = c->code[run * 16 + s] + ((uint32_t)(v < 0 ? v + (1 << s) - 1 : v) << 5);
    }
}

void fb_codes_init(fb_codes *dc, fb_codes *ac, int chroma)
{
    codes(dc, dc_bits[chroma], dc_vals);
    codes(ac, ac_bits[chroma], ac_vals[chroma]);
}

void fb_emit(fb_out *o, uint32_t bits, int n)
{
    o->room -= n;
    if (o->room > 0) { o->acc |= bits << o->room; return; }
    {
        uint32_t x = o->acc | bits >> -o->room; int i;
        for (i = 24; i >= 0; i -= 8) {
            uint8_t c = (uint8_t)(x >> i);
            *o->p++ = c;
            if (c == 0xFF) *o->p++ = 0;
        }
        o->acc = o->room ? bits << (32 + o->room) : 0;
        o->room += 32;
    }
}

static void put_value(fb_out *o, const fb_codes *c, uint32_t run, int v)
{
    int a = v < 0 ? -v : v, s = 0; uint32_t e;
    while (a >> s) s++;
    if (v < 0) v += (1 << s) - 1;
    e = c->code[run << 4 | (uint32_t)s];
    fb_emit(o, (e >> 5) | (uint32_t)v, (int)(e & 31));
}

void fb_huff_c(fb_out *o, const fb_block *b, int *dc, const fb_codes *dcc, const fb_codes *acc)
{
    int v = b->mask[0] >> 31 ? b->coef[0] : 0, z = 0, i;
    uint32_t m0 = b->mask[0] & 0x7FFFFFFFu, m1 = b->mask[1], e;

    put_value(o, dcc, 0, v - *dc);
    *dc = v;
    for (i = 1; i < 64; i++) {
        uint32_t run;
        if (!((i < 32 ? m0 : m1) & 0x80000000u >> (i & 31))) continue;
        for (run = (uint32_t)(i - z - 1); run > 15; run -= 16) { e = acc->code[0xF0]; fb_emit(o, e >> 5, (int)(e & 31)); }
        put_value(o, acc, run, b->coef[i]);
        z = i;
    }
    if (z != 63) { e = acc->code[0]; fb_emit(o, e >> 5, (int)(e & 31)); }
}

/* Fill the last byte with ones and close the file. */
void fb_finish_bits(fb_out *o)
{
    int n = 32 - o->room, i;
    if (n) {
        o->acc |= 0xFFFFFFFFu >> n;
        for (i = 24; n > 0; i -= 8, n -= 8) {
            uint8_t c = (uint8_t)(o->acc >> i);
            *o->p++ = c;
            if (c == 0xFF) *o->p++ = 0;
        }
    }
    *o->p++ = 0xFF; *o->p++ = 0xD9;
    o->acc = 0; o->room = 32;
}

/* ------------------------------------------------------------- headers */

static uint8_t *be16(uint8_t *p, int v) { *p++ = (uint8_t)(v >> 8); *p++ = (uint8_t)v; return p; }

/* Everything from the quantiser tables to the start of the picture data. */
uint32_t fb_jpeg_tables(uint8_t *out, const fb_block *ql, const fb_block *qc, int w, int h)
{
    uint8_t *p = out; int i, k, c;
    for (k = 0; k < 2; k++) {
        p = be16(p, 0xFFDB); p = be16(p, 67); *p++ = (uint8_t)k;
        for (i = 0; i < 64; i++) *p++ = (k ? qc : ql)->q[fb_zigzag[i]];
    }
    p = be16(p, 0xFFC0); p = be16(p, 17); *p++ = 8; p = be16(p, h); p = be16(p, w); *p++ = 3;
    *p++ = 1; *p++ = 0x22; *p++ = 0;
    *p++ = 2; *p++ = 0x11; *p++ = 1;
    *p++ = 3; *p++ = 0x11; *p++ = 1;
    for (k = 0; k < 4; k++) {
        const uint8_t *bits, *vals; int n = 0;
        c = k >> 1;
        bits = k & 1 ? ac_bits[c] : dc_bits[c]; vals = k & 1 ? ac_vals[c] : dc_vals;
        for (i = 0; i < 16; i++) n += bits[i];
        p = be16(p, 0xFFC4); p = be16(p, 19 + n); *p++ = (uint8_t)((k & 1) << 4 | c);
        for (i = 0; i < 16; i++) *p++ = bits[i];
        for (i = 0; i < n; i++) *p++ = vals[i];
    }
    p = be16(p, 0xFFDA); p = be16(p, 12); *p++ = 3;
    *p++ = 1; *p++ = 0x00; *p++ = 2; *p++ = 0x11; *p++ = 3; *p++ = 0x11;
    *p++ = 0; *p++ = 63; *p++ = 0;
    return (uint32_t)(p - out);
}
