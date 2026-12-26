/*
 * filmback.h - the film engine: one Canon raw file in, one finished film
 * print (a full-size JPEG) out, in about 900 KB of memory.
 *
 * Nothing in this folder knows which camera it runs on. The camera, the
 * computer program and the tests all use this same interface:
 *
 *     fb_film_parse()    read a film recipe
 *     fb_film_bake()     turn it into tables (once per film)
 *     fb_develop()       develop one frame
 *     fb_look()          a small picture of how it will look
 *
 * The engine never opens a file or asks for memory. The caller passes both
 * in, through fb_io and fb_work.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FILMBACK_H
#define FILMBACK_H

#include <stdint.h>
#include <stddef.h>

/* -------------------------------------------------------------- results */

enum {
    FB_OK = 0,
    FB_STOPPED,          /* the caller asked it to stop                   */
    FB_E_READ,           /* the raw file could not be read                */
    FB_E_WRITE,          /* the print could not be written                */
    FB_E_NOTRAW,         /* not a Canon raw file                          */
    FB_E_LAYOUT,         /* a Canon raw, but not a layout this handles    */
    FB_E_DAMAGED,        /* the picture data doesn't add up               */
    FB_E_RECIPE,         /* the film recipe can't be used                 */
    FB_E_MEMORY
};
const char *fb_error(int code);

/* ---------------------------------------------------------- film recipe */

#define FB_CURVE_MAX 20
#define FB_NAME_MAX  20
#define FB_DESC_MAX  56

typedef struct { uint8_t n, x[FB_CURVE_MAX], y[FB_CURVE_MAX]; } fb_curve;

enum { FB_WB_CAMERA, FB_WB_DAYLIGHT, FB_WB_SHADE, FB_WB_CLOUDY,
       FB_WB_TUNGSTEN, FB_WB_FLUORESCENT, FB_WB_FLASH };

/* how the film is made: for the words and the cartridge on the screen */
enum { FB_NEGATIVE, FB_SLIDE, FB_BW, FB_CINE };
#define FB_LABELS 26                    /* designs of a cartridge's label */
#define FB_WORDS_MAX 16

typedef struct {
    char     name[FB_NAME_MAX], desc[FB_DESC_MAX], maker[FB_NAME_MAX];
    uint16_t iso;                   /* 0: it has none                     */
    uint8_t  kind;                  /* FB_NEGATIVE ...                    */
    uint8_t  label, accent2[3], accent3[3];     /* its cartridge: design, second and third color */
    char     words[FB_WORDS_MAX];   /* the large ones on it, if not its name */
    uint8_t  wb;                    /* FB_WB_...                          */
    uint8_t  accent[3];             /* the film's color on screen, RGB   */
    int16_t  exposure;              /* 1/100 stop                         */
    int16_t  contrast;              /* of the base print, 100 = normal    */
    fb_curve curve[4];              /* master, red, green, blue           */
    int16_t  layers[3][3];          /* percent of red, green and blue light that each layer sees */
    int16_t  mix[3][3];             /* the same on the print              */
    int16_t  sat;                   /* 100 = unchanged                    */
    int16_t  fade[2];               /* percent of color lost in black, in white */
    int16_t  hue_sat[6], hue_rot[6], hue_lum[6];   /* R Y G C B M          */
    int16_t  split_sh[3], split_hi[3];
    int16_t  hal_amount, hal_thresh, hal_radius, hal_tint[3];
    int16_t  grain, grain_size;     /* 0..100                             */
    int16_t  sharp;                 /* 0..100                             */
    int16_t  bw_mix[3];             /* percent of R, G, B in the gray     */
    uint8_t  bw;                    /* 1: black and white through bw_mix  */
} fb_film;

/* Reads recipe text: Filmback's own .FLM files and Soup Engine's .fs
 * files. Unknown keys are skipped. Returns FB_OK, or FB_E_RECIPE with the
 * line number in *bad_line. */
int fb_film_parse(const char *text, uint32_t len, fb_film *f, int *bad_line);

/* --------------------------------------------------------------- tables */

#define FB_NODES     17                 /* color table, nodes per axis   */
#define FB_E_MAX     2047               /* top of the working scale       */
#define FB_TONE_LO   1792               /* room below and above it in     */
#define FB_TONE_N    6016               /*   the tone table               */
#define FB_AXIS_N    1024
#define FB_GRAIN_W   256                /* a piece of the film's grain,   */
#define FB_GRAIN_H   128                /*   in dots                      */
#define FB_LIT_LOW   1440               /* light on top of light: how far down it counts, */
#define FB_LIT_N     580                /*   and how many steps of 8 there are */

typedef struct {
    uint32_t cc;                        /* Cr<<16 + Cb, both x8           */
    int32_t  s;                         /* brightness shift + FB_TONE_LO  */
} fb_node;

/* Everything the inner loops need to know about a film. Keep it on a
 * 32-byte boundary. */
typedef struct {
    uint32_t axis_d[FB_AXIS_N];         /* color difference / 4 -> node, below zero in the upper half */
    uint32_t axis_g[1024];              /* green level -> node            */
    uint32_t grain[FB_GRAIN_W / 16][(FB_GRAIN_H + 8) * 4];    /* a byte a dot, 64 = none; see grain.c */
    uint32_t tint[(FB_GRAIN_H + 4) * 16];             /* the grain of the colors: red - green, blue - green */
    fb_node  node[FB_NODES * FB_NODES * FB_NODES];    /* [G][B-G][R-G]    */
    int16_t  tone[FB_TONE_N];           /* print brightness x8, -1024=0   */
    int32_t  lit[FB_LIT_N];             /* what light on light adds; see glow.c */
    uint8_t  has_glow, has_grain, bw;
    uint8_t  wb;                        /* the light the film is made for */
    int16_t  sharp;
    int16_t  hal_tint[3], hal_gain;     /* the glow's color and strength, on the working scale */
    int16_t  hal_from, hal_radius;      /* the light it starts at x256, and its size in 1/16ths of a cell */
    char     name[FB_NAME_MAX];
} fb_tables;

/* cam_xyz: the camera's color matrix as Adobe publishes it, x10000. */
int  fb_film_bake(const fb_film *f, const int16_t cam_xyz[9], fb_tables *t);

/* What the film makes of one color of a plain print, 0..255 each. For the
 * film maker's page and the tools; the camera doesn't need it. */
void fb_film_look(const fb_film *f, const float *rgb, int n, float *out);

/* --------------------------------------------------------- reading a raw */

typedef struct {
    char     make[24], model[32], date[20];
    uint16_t width, height;             /* of the raw data                */
    uint16_t left, top, out_w, out_h;   /* the part that is printed       */
    uint32_t strip_at, strip_len;       /* the raw data                   */
    uint16_t slice0, slice1;
    uint32_t small_at;                  /* small RGB picture, 0 if none   */
    uint16_t small_w, small_h;
    uint16_t wb[4];                     /* as shot, RGGB                  */
    uint16_t wb_set[6][4];              /* the camera's presets, FB_WB_DAYLIGHT first; 0: unknown */
    uint16_t orientation, iso;
    uint32_t exp_n, exp_d, fnum_n, fnum_d, focal_n, focal_d;
    int32_t  bias_n, bias_d;
    uint16_t program, metering, flash;
} fb_raw;

/* ---------------------------------------------------------------- files */

enum { FB_FILE_RAW, FB_FILE_PRINT };

typedef struct fb_job {
    uint8_t  file, write;
    volatile uint8_t busy;
    void    *buf;
    uint32_t off, len;
    int32_t  got;                       /* bytes moved, -1 on failure     */
} fb_job;

typedef struct {
    void *ctx;
    /* Begin a transfer, and wait for it. start() may do all the work at
     * once; or hand it on, so the card and the processor work together. */
    void (*start)(void *ctx, fb_job *j);
    void (*finish)(void *ctx, fb_job *j);
    /* Called for each strip of 16 rows. Return non-zero to stop. */
    int  (*tick)(void *ctx, int done, int total);
    /* Make the processor forget what it remembers of this memory, because
     * the card has written to it behind its back. NULL: the engine reads
     * past the cache instead (fb_work.uncached), which is slower. */
    void (*fresh)(void *ctx, void *buf, uint32_t len);
} fb_io;

/* --------------------------------------------------------------- memory */

#define FB_STRIDE    4640               /* samples a row; see tile.c      */
#define FB_RING_ROWS 20
#define FB_CHUNK     32768
#define FB_CLEAN     32768
#define FB_MAX_W     4400

enum { FB_M_ROWS, FB_M_IN, FB_M_OUT, FB_M_MISC, FB_M_PARTS };
uint32_t fb_need(int part);             /* bytes for each part            */

typedef struct {
    uint8_t *part[FB_M_PARTS];          /* each 32-byte aligned           */
    /* what to add to an address for the engine to read the input buffers
     * past the cache (0 where there is no such thing) */
    uint32_t uncached;
} fb_work;

/* -------------------------------------------------------------- develop */

typedef struct {
    int16_t  ev;                        /* 1/100 stop on top of the film  */
    uint8_t  quality;                   /* 50..98                         */
    uint8_t  wb;                        /* 0 as the camera measured, 1 as the film is made for */
    uint8_t  auto_ev;                   /* 1: set each print's brightness */
    uint8_t  no_grain, no_glow;
    uint8_t  stamp;                     /* the date in the corner: 0 none, 1..3 which kind */
    uint8_t  no_thumb;                  /* 1: write the file from top to bottom and never go back */
    uint32_t seed;                      /* grain                          */
    const char *software;               /* for the print's EXIF           */
    const char *note;                   /* "ROLL 3 FRAME 12 PORTRA"       */
    /* optional: a small copy of the print for the screen, which fills in
     * from the top as it develops: proof_w x proof_h of brightness, then the
     * two colors at half that each way. Both even, the width at most
     * FB_PROOF_MAX. proof_rows says how many rows are there. */
    uint8_t *proof;
    uint16_t proof_w, proof_h;
    volatile int *proof_rows;
    uint8_t *large;                     /* optional: one more like it, of another size */
    uint16_t large_w, large_h;
} fb_opts;

#define FB_PROOF_MAX 384

typedef struct {
    fb_raw   raw;
    uint32_t bytes;                     /* size of the print              */
    uint16_t black[4];
    int16_t  ev;                        /* what auto_ev chose, 1/100 stop */
    uint32_t check;                     /* of the raw samples, for tests  */
    int      stage;                     /* how far it got, for reports    */
} fb_result;

int fb_develop(const fb_work *w, const fb_io *io, const fb_tables *t,
               const fb_opts *o, fb_result *r);

/* A small picture of a raw on this film, for a contact sheet: from the little
 * one inside it, without grain, glow or date. o: ev, wb and auto_ev count.
 * out: pw * ph times brightness, blue, red, each a byte. planar: like a proof
 * instead, all the brightness, then the blue and the red at half the size. */
int fb_look(const fb_work *w, const fb_io *io, const fb_tables *t, const fb_opts *o,
            fb_raw *raw, int pw, int ph, int planar, uint8_t *out);

/* Only reads the header: for listing rolls. scratch: FB_CHUNK bytes. */
int fb_raw_info(const fb_io *io, uint8_t *scratch, uint32_t uncached, fb_raw *r);

extern const int16_t fb_matrix_5d[9];

#endif
