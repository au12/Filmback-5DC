/* exif.h - for develop.c only. GPL-2.0-or-later. Part of Filmback. */
#ifndef FB_EXIF_H
#define FB_EXIF_H
#include "fb_int.h"
#define FB_THUMB_MAX 11264
#define FB_EXIF      12288              /* bytes, start of file included  */
void fb_exif(uint8_t *p, const fb_raw *r, const fb_opts *o, int w, int h,
             const uint8_t *thumb, uint32_t thumb_len);
/* the picture in the header: 160 wide, the last few rows padding */
#define FB_THUMB_W 160
#define FB_THUMB_H 112
uint32_t fb_thumbnail(const uint8_t *proof, int rows, const fb_codes c[4], uint8_t *out, uint32_t max);
void fb_finish_bits(fb_out *o);         /* the last bits, and the end mark */
#endif
