/*
 * ljpeg.c - unpacks the raw data.
 *
 * Canon packs a raw as lossless JPEG: each sample is stored as its
 * difference from the last one of the same colour, with short codes for
 * small differences. On the 5D the packed picture is folded: its first half
 * holds the left side of the sensor and its second half the right side.
 *
 * A print is written a whole row at a time, so both sides are needed at
 * once. Rather than unpack one side to a temporary file, fb_line_skip()
 * first runs quickly over the left side to find where the right one starts,
 * and then two fb_streams unpack the two sides next to each other.
 *
 * The data can be damaged. Nothing here can read or write outside its
 * buffers whatever the bits say: every table lookup is by a fixed number of
 * bits, and the stream is padded with zeros past its end.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

#define MAX_BITS 27                     /* longest code and difference    */

int fb_huff_build(fb_huff *h, const uint8_t bits[16], const uint8_t *vals, int nvals)
{
    int l, i, k = 0, code = 0;
    memset(h, 0, sizeof *h);
    for (i = 0; i < 512; i++) { h->fast[i] = FB_H_ESC | 31u << 12; h->len[i] = 9; }
    for (l = 1; l <= 16; l++) {
        h->first[l] = (uint8_t)k; h->mincode[l] = (uint16_t)code;
        for (i = 0; i < bits[l - 1]; i++, k++, code++) {
            int s, x, n;
            if (k >= nvals || k >= 20 || code >= 1 << l) return -1;
            s = h->value[k] = vals[k];
            if (s > 15 || (l > 12 && s + l > MAX_BITS)) return -1;
            if (l > 9) continue;
            n = 1 << (9 - l);
            for (x = 0; x < n; x++) {
                uint32_t e;
                if (l + s <= 9) {       /* the difference fits as well */
                    int d = s ? x >> (9 - l - s) : 0;
                    if (s && d < 1 << (s - 1)) d -= (1 << s) - 1;
                    e = (uint32_t)d << 20 | (uint32_t)(l + s);
                } else e = FB_H_ESC | (uint32_t)s << 12 | (uint32_t)l;
                h->fast[(code << (9 - l)) + x] = e;
                h->len[(code << (9 - l)) + x] = (uint8_t)(l + s);
            }
        }
        h->maxcode[l] = bits[l - 1] ? code - 1 : -1;
        if (bits[l - 1]) h->maxlen = (uint8_t)l;
        code <<= 1;
    }
    return k ? 0 : -1;
}

static uint32_t peek(const fb_bits *b)
{
    uint32_t i = b->pos >> 5, s = b->pos & 31, v = b->w[i] << s;
    return s ? v | b->w[i + 1] >> (32 - s) : v;
}

/* One sample the long way: a big difference, or a long code. Returns the
 * difference << 20. */
uint32_t fb_long_code(fb_bits *b, const fb_huff *h)
{
    uint32_t v = peek(b), e = h->fast[v >> 23], s, l, d;
    if (!(e & FB_H_ESC)) { b->pos += e & 255; return e & 0xFFF00000u; }
    s = e >> 12 & 31; l = e & 255;
    if (s == 31) {
        for (l = 10; l <= h->maxlen; l++) {
            int code = (int)(v >> (32 - l));
            if (h->maxcode[l] >= 0 && code <= h->maxcode[l] && code >= h->mincode[l]) break;
        }
        if (l > h->maxlen) { b->bad++; b->pos += 9; return 0; }
        s = h->value[h->first[l] + (v >> (32 - l)) - h->mincode[l]];
    }
    b->pos += l + s;
    if (!s) return 0;
    d = (v << l) >> (32 - s);
    if (d < 1u << (s - 1)) d -= (1u << s) - 1;
    return d << 20;
}

/* n samples (an even number), alternating between two colours. */
void fb_run_c(fb_bits *b, const fb_huff *h, uint16_t *out, int n,
              const uint16_t *t0, const uint16_t *t1)
{
    int i;
    for (i = 0; i < n; i += 2) {
        b->pred[0] += fb_long_code(b, h); out[i]     = t0[b->pred[0] >> 20];
        b->pred[1] += fb_long_code(b, h); out[i + 1] = t1[b->pred[1] >> 20];
    }
}

/* Passing over samples only takes their lengths. */
void fb_skip_c(fb_bits *b, const fb_huff *h, int n)
{
    while (n-- > 0) b->pos += h->len[peek(b) >> 23];
}

/* ------------------------------------------------------------- streams */

static uint32_t swap(uint32_t x)
{
    return x << 24 | (x & 0xFF00) << 8 | (x >> 8 & 0xFF00) | x >> 24;
}

static void ask(fb_stream *s, int i)
{
    fb_job *j = &s->job[i];
    j->off = s->next_off;
    j->len = s->next_off < s->end ? FB_MIN(s->end - s->next_off, (uint32_t)FB_CHUNK) : 0;
    j->got = 0; j->busy = 0;
    s->next_off += j->len;
    if (j->len) s->io->start(s->io->ctx, j);
}

/* The next chunk; 0 at the end. */
static int next_chunk(fb_stream *s)
{
    fb_job *j;
    if (s->got) { ask(s, s->cur); s->cur ^= 1; }     /* hand the used one back */
    j = &s->job[s->cur];
    s->at = s->got = 0;
    if (!j->len) return 0;
    s->io->finish(s->io->ctx, j);
    if (s->io->fresh) s->io->fresh(s->io->ctx, j->buf, j->len);
    if (j->got != (int32_t)j->len) { s->failed = 1; j->len = 0; return 0; }
    s->got = j->len; s->at = s->skip; s->skip = 0;
    return 1;
}

void fb_stream_open(fb_stream *s, const fb_io *io, uint8_t *chunks, uint32_t uncached,
                    uint32_t *clean, uint32_t off, uint32_t bit, uint32_t end)
{
    int i;
    memset(s, 0, sizeof *s);
    s->io = io; s->clean = clean; s->end = end;
    s->b.w = clean; s->b.pos = bit;
    s->next_off = off & ~511u; s->skip = off & 511u;
    for (i = 0; i < 2; i++) {
        s->job[i].file = FB_FILE_RAW; s->job[i].write = 0;
        s->job[i].buf = chunks + i * FB_CHUNK;
        s->view[i] = chunks + i * FB_CHUNK + (io->fresh ? 0 : uncached);
        ask(s, i);
    }
}

void fb_stream_close(fb_stream *s)
{
    int i;
    for (i = 0; i < 2; i++) if (s->job[i].len) { s->io->finish(s->io->ctx, &s->job[i]); s->job[i].len = 0; }
}

int fb_stream_ok(fb_stream *s) { return !s->failed; }

static void put(fb_stream *s, uint32_t byte)
{
    s->acc |= byte << (24 - s->nacc);
    s->nacc += 8;
    if (s->nacc == 32) { s->clean[s->fill++] = s->acc; s->acc = 0; s->nacc = 0; }
}

/* Copies whole words, turned the right way round, until one holds a byte
 * of 0xFF. Returns how many. *acc carries the nacc bits left over. */
uint32_t fb_unstuff_c(uint32_t *acc, uint32_t nacc, const uint32_t *src,
                      uint32_t nwords, uint32_t *dst)
{
    uint32_t i, a = *acc;
    for (i = 0; i < nwords; i++) {
        uint32_t x = swap(src[i]);
        if ((~x - 0x01010101u) & x & 0x80808080u) break;
        dst[i] = nacc ? a | x >> nacc : x;
        a = nacc ? x << (32 - nacc) : 0;
    }
    *acc = a;
    return i;
}

/* Make sure this many bits are ready, and a little more. */
void fb_stream_need(fb_stream *s, uint32_t bits)
{
    uint32_t cap = FB_CLEAN / 4 - 2, keep;

    if (s->fill * 32 >= s->b.pos + bits + 64) return;
    keep = s->b.pos >> 5;
    if (keep > s->fill) keep = s->fill;
    memmove(s->clean, s->clean + keep, (s->fill - keep) * 4);
    s->fill -= keep; s->b.pos -= keep * 32;

    while (s->fill < cap) {
        const uint8_t *p;
        if (s->marker || (s->at >= s->got && !next_chunk(s))) {
            /* past the end: zeros, for as long as anyone asks */
            if (s->nacc) { put(s, 0); continue; }
            s->clean[s->fill++] = 0; s->padded++;
            if (s->fill * 32 >= s->b.pos + bits + 64) break;
            continue;
        }
        p = s->view[s->cur];
        if (!(s->at & 3) && !s->prev_ff && s->got - s->at >= 4) {
            uint32_t n = FB_MIN((s->got - s->at) >> 2, cap - s->fill), k;
            k = fb_unstuff(&s->acc, s->nacc, (const uint32_t *)(const void *)(p + s->at), n, s->clean + s->fill);
            s->fill += k; s->at += k * 4;
            if (k == n) continue;
        }
        do {
            uint32_t c = p[s->at++];
            if (s->prev_ff) {
                s->prev_ff = 0;
                if (c) { s->marker = 1; break; }     /* the end of the data */
            } else {
                put(s, c);
                s->prev_ff = c == 0xFF;
            }
        } while ((s->at & 3) && s->at < s->got);
    }
}

/* ---------------------------------------------------------------- lines */

void fb_line(fb_stream *s, const fb_huff *h, uint16_t *a, uint16_t *b, int half,
             const uint16_t *red, const uint16_t *green, const uint16_t *blue)
{
    fb_stream_need(s, (uint32_t)half * MAX_BITS);
    s->b.pred[0] = s->first[0]; s->b.pred[1] = s->first[1];
    fb_run_c(&s->b, h, a, 2, red, green);
    s->first[0] = s->b.pred[0]; s->first[1] = s->b.pred[1];
    fb_run(&s->b, h, a + 2, half - 2, red, green);
    fb_stream_need(s, (uint32_t)half * MAX_BITS);
    fb_run(&s->b, h, b, half, green, blue);
}

void fb_line_skip(fb_stream *s, const fb_huff *h, int half)
{
    int i;
    fb_stream_need(s, (uint32_t)half * MAX_BITS);
    s->first[0] += fb_long_code(&s->b, h);
    s->first[1] += fb_long_code(&s->b, h);
    if (h->maxlen > 9) for (i = 2; i < half; i++) fb_long_code(&s->b, h);
    else fb_skip(&s->b, h, half - 2);
    fb_stream_need(s, (uint32_t)half * MAX_BITS);
    if (h->maxlen > 9) for (i = 0; i < half; i++) fb_long_code(&s->b, h);
    else fb_skip(&s->b, h, half);
}

/* Walk back from the last byte taken from the file, over the bits that are
 * still waiting. */
void fb_stream_tell(fb_stream *s, uint32_t *off, uint32_t *bit)
{
    uint32_t left = s->fill * 32 + s->nacc - s->b.pos, end, at, have, i, need;
    fb_job j; const uint8_t *p = s->view[0];

    end = s->job[s->cur].off + s->at;
    if (s->prev_ff) end++;                  /* its zero hasn't been read yet */
    fb_stream_close(s);
    need = (left + 7) / 8;
    *off = end; *bit = 0;
    memset(&j, 0, sizeof j);
    j.file = FB_FILE_RAW; j.buf = s->job[0].buf;
    for (at = end; need; ) {
        have = FB_MIN(at, (uint32_t)FB_CHUNK - 512);
        j.off = (at - have + 511) & ~511u;
        if (j.off >= at) j.off = at & ~511u;
        if (j.off == at && at) j.off -= 512;
        j.len = at - j.off; j.got = 0;
        if (!j.len) { s->failed = 1; return; }
        s->io->start(s->io->ctx, &j); s->io->finish(s->io->ctx, &j);
        if (s->io->fresh) s->io->fresh(s->io->ctx, j.buf, j.len);
        if (j.got != (int32_t)j.len) { s->failed = 1; return; }
        for (i = j.len; i > 1 && need; need--)
            i -= p[i - 1] == 0 && p[i - 2] == 0xFF ? 2 : 1;
        if (j.off == 0 && need) { s->failed = 1; return; }
        at = j.off + i;
        if (!need) { *off = at; *bit = (0 - left) & 7; return; }
    }
}
