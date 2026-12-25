/*
 * arm_main.c - the engine as an ARM program, for timing and checking it
 * without a camera around it. armbench.c runs it on the emulated processor
 * and answers its calls.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../engine/fb_int.h"

#define HOST(n) ((int (*)(uint32_t, uint32_t, uint32_t, uint32_t))(0xFFF00000u + 16u * (n)))

static void start(void *ctx, fb_job *j)
{
    (void)ctx;
    j->got = HOST(j->write ? 2 : 1)(j->off, (uint32_t)j->buf, j->len, 0);
}
static void finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }
static int  tick(void *ctx, int done, int total) { (void)ctx; HOST(3)((uint32_t)done, (uint32_t)total, 0, 0); return 0; }

/* forget what the cache holds of this memory, a line at a time */
static void fresh(void *ctx, void *buf, uint32_t len)
{
    uint32_t a = (uint32_t)buf & ~31u, e = (uint32_t)buf + len;
    (void)ctx;
    for (; a < e; a += 32) __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" : : "r"(a));
}

/* mode 0: develop. The host left the recipe at text and the options in o. */
int arm_main(const char *text, uint32_t len, const fb_opts *o, uint8_t *mem)
{
    static fb_film film; fb_io io; fb_work w; static fb_result r; fb_tables *t; int rc, i, line;
    io.ctx = 0; io.start = start; io.finish = finish; io.tick = tick; io.fresh = fresh;
    rc = fb_film_parse(text, len, &film, &line);
    if (rc) return rc;
    t = (fb_tables *)(void *)mem; mem += (sizeof *t + 31) & ~31u;
    HOST(4)(0, 0, 0, 0);
    rc = fb_film_bake(&film, fb_matrix_5d, t);
    HOST(4)(1, 0, 0, 0);
    if (rc) return rc;
    for (i = 0; i < FB_M_PARTS; i++) { w.part[i] = mem; mem += (fb_need(i) + 31) & ~31u; }
    w.uncached = 0x10000000u;
    rc = fb_develop(&w, &io, t, o, &r);
    HOST(4)(2, (uint32_t)r.stage, r.bytes, r.check);
    return rc;
}

/* Pieces, for the tests that hold assembly against C. */
typedef void (*fn)(void);
const fn arm_table[] = {
    (fn)arm_main,
    (fn)fb_run_c, (fn)fb_skip_c, (fn)fb_unstuff_c, (fn)fb_tile_green_c, (fn)fb_tile_render_c, (fn)fb_dct_c, (fn)fb_huff_c, (fn)fb_spot_look_c, (fn)fb_tile_calm_c, (fn)fb_tile_glow_c,
#ifndef FB_NO_ASM
    (fn)fb_run_arm, (fn)fb_skip_arm, (fn)fb_unstuff_arm, (fn)fb_tile_green_arm, (fn)fb_tile_render_arm, (fn)fb_dct_arm, (fn)fb_huff_arm, (fn)fb_spot_look_arm, (fn)fb_tile_calm_arm, (fn)fb_tile_glow_arm,
#endif
};

/* gcc may call these */
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *a = d; const uint8_t *b = s;
    if (!(((uintptr_t)a | (uintptr_t)b) & 3))
        for (; n >= 4; n -= 4, a += 4, b += 4) *(uint32_t *)(void *)a = *(const uint32_t *)(const void *)b;
    while (n--) *a++ = *b++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *a = d; const uint8_t *b = s;
    if (a <= b || a >= b + n) return memcpy(d, s, n);
    while (n--) a[n] = b[n];
    return d;
}
void *memset(void *d, int c, size_t n)
{
    uint8_t *a = d;
    while (n && ((uintptr_t)a & 3)) { *a++ = (uint8_t)c; n--; }
    for (; n >= 4; n -= 4, a += 4) *(uint32_t *)(void *)a = (uint8_t)c * 0x01010101u;
    while (n--) *a++ = (uint8_t)c;
    return d;
}
int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;
    for (; n; n--, x++, y++) if (*x != *y) return *x - *y;
    return 0;
}
