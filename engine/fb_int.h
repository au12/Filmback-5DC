/*
 * fb_int.h - shared by the files of the engine, and by nothing else.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_INT_H
#define FB_INT_H

#include "filmback.h"
#include <string.h>

#define FB_CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define FB_MIN(a, b) ((a) < (b) ? (a) : (b))
#define FB_MAX(a, b) ((a) > (b) ? (a) : (b))

/* What runs for every piece of a picture lies side by side in memory, one
 * part for rendering and one for coding, so that each fits into the
 * processor's cache without its functions pushing each other out. The linker
 * scripts know these names. */
#ifdef __arm__
#define FB_RENDER __attribute__((noinline, section(".text.fb_render")))
#define FB_PRINT  __attribute__((noinline, section(".text.fb_print")))
#else
#define FB_RENDER
#define FB_PRINT
#endif

/* The working scale: 0..2047, close to logarithmic. 205 steps are one stop
 * of light; near black it straightens out so that noise stays small.
 *     E(L) = 64 + 205 * log2(1 + 128 L)       L = 1: green clips        */
#define FB_E_ZERO 64
#define FB_E_STOP 205
#define FB_E_KNEE 128

/* ---- compressed raw data (ljpeg.c) ---- */

#define FB_H_ESC 0x100u                 /* table entry: take the long way */

typedef struct {
    /* The next 9 bits of the stream index this. Short codes: difference
     * << 20 + bits to skip, code and difference in one step. Others:
     * FB_H_ESC + category << 12 + bits of the code. */
    uint32_t fast[512];
    uint8_t  len[512];                  /* bits of code and difference    */
    int32_t  maxcode[18];
    uint8_t  first[17], value[20];
    uint16_t mincode[17];
    uint8_t  maxlen;
} fb_huff;

typedef struct {
    const uint32_t *w;                  /* the stream, as 32-bit numbers  */
    uint32_t pos;                       /* place in it, in bits           */
    uint32_t pred[2];                   /* last sample of each kind << 20. On an even word: arm/ljpeg.S takes both at once */
    uint32_t bad;                       /* codes that don't exist         */
} __attribute__((aligned(8))) fb_bits;

/* One half of the picture's compressed data, read ahead in chunks. */
typedef struct {
    const fb_io *io;
    fb_job   job[2];
    const uint8_t *view[2];             /* the chunks, as we read them    */
    uint32_t next_off, end;             /* next part of the file to fetch */
    uint32_t at, got;                   /* place in the current chunk     */
    uint32_t skip;                      /* bytes to pass over at the start */
    uint8_t  cur, failed, marker, prev_ff;
    uint32_t nacc, acc;                 /* bits waiting for a full word   */
    uint32_t *clean;                    /* the stream without its padding */
    uint32_t fill;                      /* words in it                    */
    uint32_t padded;                    /* words made up past the end     */
    uint32_t first[2];                  /* first column's predictors      */
    fb_bits  b;
} fb_stream;

int  fb_huff_build(fb_huff *h, const uint8_t bits[16], const uint8_t *vals, int nvals);
void fb_stream_open(fb_stream *s, const fb_io *io, uint8_t *chunks, uint32_t uncached,
                    uint32_t *clean, uint32_t off, uint32_t bit, uint32_t end);
void fb_stream_need(fb_stream *s, uint32_t bits);
void fb_stream_close(fb_stream *s);
int  fb_stream_ok(fb_stream *s);
/* One line of the compressed picture: two half rows of raw samples, a and
 * b, each sample through the table for its color. */
void fb_line(fb_stream *s, const fb_huff *h, uint16_t *a, uint16_t *b, int half,
             const uint16_t *red, const uint16_t *green, const uint16_t *blue);
void fb_line_skip(fb_stream *s, const fb_huff *h, int half);
/* The stream's present place, as a file offset and a bit. Ends the stream. */
void fb_stream_tell(fb_stream *s, uint32_t *off, uint32_t *bit);

/* the loops that matter, in C and in ARM assembly */
void     fb_run_c(fb_bits *b, const fb_huff *h, uint16_t *out, int n,
                  const uint16_t *t0, const uint16_t *t1);
void     fb_skip_c(fb_bits *b, const fb_huff *h, int n);
uint32_t fb_unstuff_c(uint32_t *acc, uint32_t nacc, const uint32_t *src,
                      uint32_t nwords, uint32_t *dst);
void     fb_run_arm(fb_bits *b, const fb_huff *h, uint16_t *out, int n,
                    const uint16_t *t0, const uint16_t *t1);
void     fb_skip_arm(fb_bits *b, const fb_huff *h, int n);
uint32_t fb_unstuff_arm(uint32_t *acc, uint32_t nacc, const uint32_t *src,
                        uint32_t nwords, uint32_t *dst);
uint32_t fb_long_code(fb_bits *b, const fb_huff *h);

/* ---- rendering (tile.c) ---- */

/* Everything the tile code needs, in one place so that one register can
 * reach it. arm/tile.S knows the order: keep the two in step. */
typedef struct {
    const fb_node  *node;               /*   0 */
    const int16_t  *tone;               /*   4 */
    const uint32_t *axis_d;             /*   8 */
    const uint32_t *axis_g;             /*  12 */
    int32_t   dir_thr;                  /*  16 : how sure a direction must be, x65536 */
    uint32_t  clip_two;                 /*  20 : green nearly clipped above: level << 17 */
    uint32_t *gline;                    /*  24 : green rows kept from above, 16 words a tile */
    uint32_t *cline;                    /*  28 : and color rows          */
    int16_t  *y;                        /*  32 : out: brightness x8, 16 x 8 */
    int16_t  *c;                        /*  36 : out: Cb x8, 8 x 4, and Cr on its right */
    uint32_t  green[10 * 9];            /*  40 : 18 across, 10 down, in pairs */
    uint32_t  chroma[6 * 10];           /* 400 : (R-G) << 16 | (B-G)      */
    uint32_t  left[2][22];              /* 640 : columns kept from the left, for each half */
} fb_tile;

/* half: 0 for the upper 8 rows of a 16 x 16 piece of the print, 1 for the
 * lower. raw and y must be on 32-byte boundaries for the assembly, c on 16. */
void fb_tile_green_c(fb_tile *t, const uint16_t *raw, int half);
void fb_tile_render_c(fb_tile *t, const uint32_t *upper, const uint32_t *lower, const uint32_t *tint);
void fb_tile_green_arm(fb_tile *t, const uint16_t *raw, int half);
void fb_tile_render_arm(fb_tile *t, const uint32_t *upper, const uint32_t *lower, const uint32_t *tint);

/* ---- hot pixels and specks of color (clean.c) ---- */

typedef struct {
    uint32_t over2[2];                  /* for fb_spot_look()             */
    uint16_t over[3];                   /* how far a hot pixel stands out: red, green, blue */
    uint16_t bright;                    /* above this none can            */
    uint16_t pull[32];                  /* for fb_tile_calm(), at each 64th of the scale; 0: leave it */
} fb_clean;

void     fb_clean_for(fb_clean *c, const fb_raw *r, const int16_t *tone, int range, uint32_t dark, uint32_t gain, uint32_t gr, uint32_t gb);
void     fb_spots(uint16_t *at, const fb_clean *c);
uint32_t fb_spot_look_c(const uint16_t *at, int pairs, const uint32_t over[2]);
uint32_t fb_spot_look_arm(const uint16_t *at, int pairs, const uint32_t over[2]);
void     fb_calm(fb_tile *t, int half, const fb_clean *c);
void     fb_tile_calm_c(fb_tile *t, int half, uint32_t pull);
void     fb_tile_calm_arm(fb_tile *t, int half, uint32_t pull);

/* ---- grain (grain.c) ---- */

/* How strong GRAIN 1 is in the middle grays, in 255ths of the brightness of
 * the print. At this GRAIN 27 is what scans of CineStill 800T have. */
#define FB_GRAIN_AMP 0.2f
#define FB_GRAIN_TINT 24

void fb_grain_make(const fb_film *f, float slope, fb_tables *t);
void fb_grain_row(uint32_t down, uint32_t seed, int cols, uint16_t *one, uint16_t *two, uint16_t *tint);
int  fb_grain_dot(const fb_tables *t, const uint16_t *one, const uint16_t *two, int x, int y);

/* ---- the glow round lights (glow.c) ---- */

#define FB_GLOW_W 384                   /* the same as the raw's small picture */
#define FB_GLOW_H 256
#define FB_GLOW_STEP 12                 /* a glow of n is n * STEP - NONE on the working scale */
#define FB_GLOW_NONE 1024
#define FB_GLOW_AMP (1.0f / 6000.0f)    /* how much of the light HALATION 1 brings back */

uint8_t fb_glow_cell(uint32_t light, int full);
int  fb_glow_make(const fb_tables *t, uint8_t *map, uint32_t gain, void *rows, void *clean);
void fb_glow_cross(uint32_t *cross, int cols);
int  fb_glow_line(const uint8_t *map, int16_t *out, const uint32_t *cross, int cols, int y, int rows);
void fb_glow_tile(fb_tile *t, int half, const fb_tables *f, const int16_t *a, const int16_t *b);
void fb_tile_glow_c(fb_tile *t, const int32_t f[4][3], const int32_t rb[2], const int32_t *add);
void fb_tile_glow_arm(fb_tile *t, const int32_t f[4][3], const int32_t rb[2], const int32_t *add);

/* ---- shared by develop.c and contact.c ---- */
uint32_t fb_small_light(int v);         /* what 8 bits of a raw's small picture mean */
int  fb_meter(const uint32_t hist[64]); /* 1/100 stop */
void fb_balance(const fb_raw *r, const fb_opts *o, const fb_tables *t, uint32_t *gr, uint32_t *gb);

/* ---- the date in the corner (stamp.c) ---- */

#define FB_STAMP_W 168                  /* cells, about 4 dots of the print each */
#define FB_STAMP_H 40
typedef struct {
    int      x, y, w, h, cell, step;    /* where on the print, in dots    */
    int16_t  e[3][256];                 /* its light on the working scale, for red, green, blue */
    uint8_t  m[FB_STAMP_W * FB_STAMP_H];
} fb_stamp;
int  fb_stamp_make(fb_stamp *s, int style, const char *date, int pw, int ph, void *room);  /* room: 16 KB to work in */
int  fb_stamp_at(const fb_stamp *s, int x, int y);
int  fb_stamp_add(int was, int e, const int32_t *add);
void fb_stamp_row(const fb_stamp *s, uint16_t *row, int y, int odd, const int32_t *add);

/* ---- the JPEG (jpeg.c) ---- */

/* The variable-length codes. code: [zeros before it << 4 | size of the
 * value], the code with room for the value's bits below it, << 5, + the
 * number of bits altogether. small: the same for values from -8 to 7, with
 * the value's bits already in place, [value + 8 << 4 | zeros before it] so
 * that the common ones are neighbors. */
typedef struct { uint32_t code[256], small[256]; } fb_codes;

typedef struct {
    uint8_t *p;                         /* next byte                      */
    uint32_t acc;                       /* bits waiting, from the top     */
    int32_t  room;                      /* free bits in acc, 1..32        */
} fb_out;

/* A block on its way through the coder, and what its kind needs. The
 * assembly in arm/jpeg.S knows this order. */
typedef struct {
    int16_t  coef[64];                  /*   0 : zigzag order, where mask says so */
    uint32_t recip[32];                 /* 128 : 1/step, [row pair][column] */
    int16_t  tmp[64];                   /* 256 */
    uint32_t mask[2];                   /* 384 : which values are not zero */
    uint8_t  zpos[64];                  /* 392 : place in the file        */
    uint8_t  q[64];                     /*       step, natural order      */
} fb_block;

/* in: 8 x 8 values x8, 16 apart, on a 16-byte boundary. quiet: look first
 * whether the finer half has anything in it (worth it for color). */
void fb_dct_c(const int16_t *in, fb_block *b, int quiet);
void fb_huff_c(fb_out *o, const fb_block *b, int *dc, const fb_codes *dcc, const fb_codes *acc);
void fb_dct_arm(const int16_t *in, fb_block *b, int quiet);
void fb_huff_arm(fb_out *o, const fb_block *b, int *dc, const fb_codes *dcc, const fb_codes *acc);
void fb_emit(fb_out *o, uint32_t bits, int n);

void fb_quant_init(fb_block *b, const uint8_t base[64], int quality, int sharp, int is_luma);
void fb_codes_init(fb_codes *dc, fb_codes *ac, int chroma);
uint32_t fb_jpeg_tables(uint8_t *p, const fb_block *ql, const fb_block *qc, int w, int h);
extern const uint8_t fb_zigzag[64], fb_q_luma[64], fb_q_chroma[64];

/* ---- the rest ---- */

int  fb_cr2_parse(const fb_io *io, uint8_t *buf, uint32_t uncached, fb_raw *r);
void fb_channel_table(uint16_t *t, int black, int white, uint32_t gain_q12, uint32_t lim_q12);
int  fb_e_of(uint32_t lin_q16);
int  fb_stops(uint32_t x);

float fb_log2f(float x);
float fb_exp2f(float x);
float fb_powf(float x, float e);
float fb_sqrtf(float x);

/* n bytes, a multiple of 32, both on 32-byte boundaries; to below from */
void fb_copy_c(void *to, const void *from, uint32_t n);
void fb_copy_arm(void *to, const void *from, uint32_t n);

/* which versions to use */
#if defined(__arm__) && !defined(FB_NO_ASM)
#define fb_run     fb_run_arm
#define fb_skip    fb_skip_arm
#define fb_unstuff fb_unstuff_arm
#define fb_tile_green  fb_tile_green_arm
#define fb_tile_render fb_tile_render_arm
#define fb_dct     fb_dct_arm
#define fb_huffman fb_huff_arm
#define fb_copy    fb_copy_arm
#define fb_spot_look fb_spot_look_arm
#define fb_tile_calm fb_tile_calm_arm
#define fb_tile_glow fb_tile_glow_arm
#else
#define fb_run     fb_run_c
#define fb_skip    fb_skip_c
#define fb_unstuff fb_unstuff_c
#define fb_tile_green  fb_tile_green_c
#define fb_tile_render fb_tile_render_c
#define fb_dct     fb_dct_c
#define fb_huffman fb_huff_c
#define fb_copy    fb_copy_c
#define fb_spot_look fb_spot_look_c
#define fb_tile_calm fb_tile_calm_c
#define fb_tile_glow fb_tile_glow_c
#endif

#endif
