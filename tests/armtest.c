/*
 * armtest.c - holds each assembly loop against its C version, both running
 * on the emulated processor, on random and on awkward data.
 *
 *     armtest PROGRAM.elf [rounds]
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../vcam/cpu.h"

#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { F_MAIN, F_RUN, F_SKIP, F_UNSTUFF, F_GREEN, F_RENDER, F_DCT, F_HUFF, F_LOOK, F_CALM, F_GLOW, F_N };

static cpu a, b;                        /* two processors, same memory    */
static uint32_t fn_c[F_N], fn_s[F_N];
static uint64_t cyc_c[F_N], cyc_s[F_N], count[F_N];
static uint32_t seed = 1;

static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

static void load(cpu *c, const char *path)
{
    static uint8_t buf[4 << 20]; FILE *f = fopen(path, "rb"); int i; const Elf32_Ehdr *h; const Elf32_Phdr *p;
    if (!f || !fread(buf, 1, sizeof buf, f)) { fprintf(stderr, "armtest: cannot read %s\n", path); exit(2); }
    fclose(f);
    h = (const void *)buf; p = (const void *)(buf + h->e_phoff);
    for (i = 0; i < h->e_phnum; i++) if (p[i].p_type == PT_LOAD) memcpy(c->ram + p[i].p_vaddr, buf + p[i].p_offset, p[i].p_filesz);
}

static uint32_t call(cpu *c, uint32_t fn, const uint32_t *arg, int n, uint64_t *cycles)
{
    int i; uint64_t t0; uint32_t keep[8];
    c->r[13] = 0x2F0000 - 64;
    for (i = 0; i < n; i++) if (i < 4) c->r[i] = arg[i]; else cpu_poke32(c, c->r[13] + 4u * (uint32_t)(i - 4), arg[i]);
    for (i = 4; i < 12; i++) c->r[i] = keep[i - 4] = 0x11111111u * (uint32_t)i;
    c->r[14] = 0xFFFF0000u; c->r[15] = fn; t0 = c->cyc;
    for (;;) {
        int why = cpu_run(c, c->cyc + 100000000ull);
        if (why == CPU_FAULT) { printf("FAULT %s\n", c->fault); exit(1); }
        if (why == CPU_ROM && c->r[15] == 0xFFFF0000u) break;
        if (why == CPU_BUDGET) { printf("STUCK\n"); exit(1); }
        if (why == CPU_ROM) { printf("left for %08X\n", c->r[15]); exit(1); }
    }
    *cycles += c->cyc - t0;
    for (i = 4; i < 12; i++) if (c->r[i] != keep[i - 4]) { printf("r%d not kept\n", i); exit(1); }
    if (c->r[13] != 0x2F0000 - 64) { printf("stack not kept\n"); exit(1); }
    return c->r[0];
}

/* Run the C version on one processor and the assembly on the other, from
 * the same memory, and compare everything they wrote. */
static void both(const char *name, int f, const uint32_t *arg, int n, uint32_t lo, uint32_t hi)
{
    uint32_t ra, rb, i;
    cpu_clean_all(&a, 1);
    cpu_clean_all(&b, 1);
    memcpy(b.ram + 0x200000, a.ram + 0x200000, 0x400000);
    ra = call(&a, fn_c[f], arg, n, &cyc_c[f]); rb = call(&b, fn_s[f], arg, n, &cyc_s[f]);
    count[f]++;
    cpu_clean_all(&a, 1); cpu_clean_all(&b, 1);
    if ((f == F_UNSTUFF || f == F_LOOK) && ra != rb) { printf("%s: returned %u, C %u\n", name, rb, ra); exit(1); }
    for (i = lo; i < hi; i += 2) if (memcmp(a.ram + i, b.ram + i, 2)) {
        printf("%s: differs at +%u: C %04X, assembly %04X (test %llu)\n", name, i - lo,
               *(uint16_t *)(void *)(a.ram + i), *(uint16_t *)(void *)(b.ram + i), (unsigned long long)count[f]);
        exit(1);
    }
}

static void w32(uint32_t at, uint32_t v) { memcpy(a.ram + at, &v, 4); }
static void w16(uint32_t at, uint32_t v) { uint16_t x = (uint16_t)v; memcpy(a.ram + at, &x, 2); }

#define BITS  0x200000u
#define HUFFT 0x201000u
#define TAB0  0x210000u
#define TAB1  0x212000u
#define WORDS 0x220000u
#define OUT   0x240000u
#define TILE  0x250000u
#define RAW   0x260000u
#define NODES 0x300000u
#define TONES 0x320000u
#define AXES  0x330000u
#define GRAIN 0x340000u
#define LINES 0x350000u
#define TINT  0x360000u

/* the 5D's code table, and one with long codes in it */
static void huff_table(int kind)
{
    static const uint8_t bits[2][16] = { { 0,2,2,2,3,1,1,1,1 }, { 0,1,3,2,2,1,1,1,0,1,1,1 } };
    static const uint8_t vals[2][14] = { { 4,5,3,6,7,2,8,0,1,9,10,12,11 }, { 4,5,3,6,7,2,8,0,1,9,10,12,11,13 } };
    int l, i, k = 0, code = 0, x; uint8_t *len = a.ram + HUFFT + 2048;
    memset(a.ram + HUFFT, 0, 4096);
    for (i = 0; i < 512; i++) { w32(HUFFT + 4u * (uint32_t)i, 0x100u | 31u << 12); len[i] = 9; }
    for (l = 1; l <= 16; l++) {
        a.ram[HUFFT + 2048 + 512 + 72 + (uint32_t)l] = (uint8_t)k;
        w16(HUFFT + 2048 + 512 + 72 + 17 + 20 + 1 + 2u * (uint32_t)l, (uint32_t)code);
        for (i = 0; i < bits[kind][l - 1]; i++, k++, code++) {
            int s = vals[kind][k];
            a.ram[HUFFT + 2048 + 512 + 72 + 17 + (uint32_t)k] = (uint8_t)s;
            if (l > 9) continue;
            for (x = 0; x < 1 << (9 - l); x++) {
                uint32_t e;
                if (l + s <= 9) { int d = s ? x >> (9 - l - s) : 0; if (s && d < 1 << (s - 1)) d -= (1 << s) - 1; e = (uint32_t)d << 20 | (uint32_t)(l + s); }
                else e = 0x100u | (uint32_t)s << 12 | (uint32_t)l;
                w32(HUFFT + 4u * (uint32_t)((code << (9 - l)) + x), e); len[(code << (9 - l)) + x] = (uint8_t)(l + s);
            }
        }
        w32(HUFFT + 2048 + 512 + 4u * (uint32_t)l, bits[kind][l - 1] ? (uint32_t)(code - 1) : 0xFFFFFFFFu);
        if (bits[kind][l - 1]) a.ram[HUFFT + 2048 + 512 + 72 + 17 + 20 + 1 + 34] = (uint8_t)l;
        code <<= 1;
    }
}

int main(int argc, char **argv)
{
    int rounds = argc > 2 ? atoi(argv[2]) : 200, i, k, t; uint32_t arg[8], tab[24];
    static const char *const names[F_N] = { "", "fb_run", "fb_skip", "fb_unstuff", "fb_tile_green", "fb_tile_render", "fb_dct", "fb_huff", "fb_spot_look", "fb_tile_calm", "fb_tile_glow" };
    if (argc < 2 || cpu_init(&a, NULL) || cpu_init(&b, NULL)) return 2;
    load(&a, argv[1]); load(&b, argv[1]);
    a.mode = b.mode = 0x13;
    memcpy(tab, a.ram + 0x980000, sizeof tab);
    for (i = 1; i < F_N; i++) { fn_c[i] = tab[i]; fn_s[i] = tab[i + F_N - 1]; }

    for (t = 0; t < rounds; t++) {
        /* ---- unpacking: from plausible streams to pure noise */
        huff_table(t % 5 == 4);
        for (i = 0; i < 4096; i++) { w16(TAB0 + 2u * (uint32_t)i, (uint32_t)i); w16(TAB1 + 2u * (uint32_t)i, 4095u - (uint32_t)i); }
        for (i = 0; i < 16384; i++) {
            uint32_t x = rnd();
            if (t % 3 == 0) x &= rnd() | rnd();
            if (t % 3 == 1) x &= rnd();
            w32(WORDS + 4u * (uint32_t)i, x);
        }
        w32(BITS, WORDS); w32(BITS + 4, rnd() % 5000); w32(BITS + 8, rnd() << 20); w32(BITS + 12, rnd() << 20); w32(BITS + 16, 0);
        k = (int)(rnd() % 40) * 2 + (t & 1 ? 2236 : 0);
        arg[0] = BITS; arg[1] = HUFFT; arg[2] = OUT + 16; arg[3] = (uint32_t)k; arg[4] = TAB0; arg[5] = TAB1;
        both("fb_run", F_RUN, arg, 6, BITS, OUT + 0x2000);
        if (t % 5 != 4) {
            arg[2] = (uint32_t)k + (rnd() & 1);
            both("fb_skip", F_SKIP, arg, 3, BITS, BITS + 32);
        }
        for (i = 0; i < 2048; i++) { uint32_t x = rnd(); if (t % 4 == 3 && !(rnd() & 63)) x |= 0xFFu << (8 * (rnd() & 3)); else if (t % 4 != 2) x &= 0xFEFEFEFEu; w32(WORDS + 4u * (uint32_t)i, x); }
        k = (int)(rnd() & 3) * 8;
        w32(BITS, k ? rnd() << (32 - k) : 0);
        arg[0] = BITS; arg[1] = (uint32_t)k; arg[2] = WORDS + 4 * (rnd() & 7); arg[3] = rnd() % 1500; arg[4] = OUT + 4 * (rnd() & 7);
        { uint32_t before = seed; both("fb_unstuff", F_UNSTUFF, arg, 5, BITS, BITS + 4); seed = before; }
        { uint32_t n = a.r[0]; if (memcmp(a.ram + arg[4], b.ram + arg[4], n * 4)) { printf("fb_unstuff: words differ\n"); return 1; } }
        if (argc > 3 && !strcmp(argv[3], "unpack")) continue;

        /* ---- a tile */
        for (i = 0; i < 24 * 4640; i++) {
            int base = 200 + (int)(rnd() % 40), x = i % 4640, y = i / 4640;
            if (t % 4 == 0) base = 8 + (int)(rnd() % 2040);
            else if (t % 4 == 1) base += x * 3 + y * 11;
            else if (t % 4 == 2) base = (x * 7 + y * 5) % 97 > 48 ? 1700 : 90 + (int)(rnd() & 15);
            else base = 1480 + (int)(rnd() % 60) + ((x & 1) == (y & 1) ? (t & 8 ? 120 : -300) : 0);
            w16(RAW + 2u * (uint32_t)i, (uint32_t)(base < 8 ? 8 : base > 2047 ? 2047 : base));
        }
        for (i = 0; i < 2000; i++) w32(TILE + 4u * (uint32_t)i, 0);
        for (i = 0; i < 150; i++) w32(TILE + 40 + 4u * (uint32_t)i, (rnd() % 1500 + 100) << 16 | (rnd() % 1500 + 100));
        for (i = 0; i < 44; i++) w32(TILE + 640 + 4u * (uint32_t)i, (rnd() % 1500 + 100) << 16 | (rnd() % 1500 + 100));
        for (i = 0; i < 32; i++) w32(LINES + 4u * (uint32_t)i, (rnd() % 1500 + 100) << 16 | (rnd() % 1500 + 100));
        w32(TILE, NODES); w32(TILE + 4, TONES); w32(TILE + 8, AXES); w32(TILE + 12, AXES + 4096);
        w32(TILE + 16, (rnd() % 60) << 16); w32(TILE + 20, (rnd() % 400 + 1300) << 17); w32(TILE + 24, LINES); w32(TILE + 28, LINES + 64); w32(TILE + 32, LINES + 1024); w32(TILE + 36, LINES + 2048);
        if (!t) {
            for (i = 0; i < 17 * 17 * 17; i++) { int cr = (int)(rnd() % 2047) - 1023, cb = (int)(rnd() % 2047) - 1023; w32(NODES + 8u * (uint32_t)i, ((uint32_t)cr << 16) + (uint32_t)cb); w32(NODES + 8u * (uint32_t)i + 4, 1792 - 480 + rnd() % 961); }
            for (i = 0; i < 6600; i++) w16(TONES - 512 + 2u * (uint32_t)i, (uint32_t)(i * 2040 / 6600 - 1024));
            for (i = 0; i < 1024; i++) { w32(AXES + 4u * (uint32_t)i, (rnd() % 33) << 16 | (rnd() & 15) * 8); w32(AXES + 4096 + 4u * (uint32_t)i, (rnd() % 33) << 16 | (rnd() & 15) * 2312); }
            for (i = 0; i < 136 * 64; i++) w32(GRAIN + 4u * (uint32_t)i, (rnd() & 0x7F7F7F7Fu) | (i % 97 ? 0 : 0x7F7F7F7Fu));
            for (i = 0; i < 132 * 16; i++) { int x = (int)(rnd() % 4001) - 2000, y = (int)(rnd() % 4001) - 2000; w32(TINT + 4u * (uint32_t)i, ((uint32_t)y << 16) + (uint32_t)x); }
        }
        arg[0] = TILE; arg[1] = RAW + 2 * 4640 * 2 + 32; arg[2] = rnd() & 1;    /* on a cache line */
        both("fb_tile_green", F_GREEN, arg, 3, TILE + 24, TILE + 816);
        if (memcmp(a.ram + LINES, b.ram + LINES, 128)) { printf("fb_tile_green: saved rows differ\n"); return 1; }
        k = (int)arg[2];
        for (i = 0; i < 580; i++) w32(LINES + 4096 + 4u * (uint32_t)i, (uint32_t)(i < 180 ? i * i / 160 : i * 8 - 1240));
        for (i = 0; i < 12; i++) w32(LINES + 3072 + 4u * (uint32_t)i, i % 3 ? (rnd() % 200 - 100) << 16 | (rnd() & 0xFFFF) : (rnd() % 4000 - 600) << 16 | (rnd() & 0xFFFF));
        for (i = 0; i < 2; i++) w32(LINES + 3072 + 48 + 4u * (uint32_t)i, (rnd() % 900 - 450) << 16);
        arg[1] = LINES + 3072; arg[2] = LINES + 3072 + 48; arg[3] = LINES + 4096;
        both("fb_tile_glow", F_GLOW, arg, 4, TILE + 24, TILE + 816);
        arg[1] = (uint32_t)k; arg[2] = 16u << rnd() % 7;
        both("fb_tile_calm", F_CALM, arg, 3, TILE + 24, TILE + 816);
        if (memcmp(a.ram + LINES, b.ram + LINES, 128)) { printf("fb_tile_calm: saved row differs\n"); return 1; }
        arg[1] = GRAIN + 16 * (rnd() & 15) + 256 * (rnd() & 127); arg[2] = GRAIN + 16 * (rnd() & 15) + 256 * ((rnd() & 127) + 8); arg[3] = TINT + 32 * (rnd() & 255);
        both("fb_tile_render", F_RENDER, arg, 4, LINES + 1024, LINES + 2048 + 128);
        /* a few that stick out, in rows of their own */
        for (i = 0; i < 6; i++) { uint32_t p = RAW + 2 * (4640 * (8 + rnd() % 16) + 64 + rnd() % 24), v; uint16_t x; memcpy(&x, a.ram + p, 2); v = x + rnd() % 500; w16(p, v > 2047 ? 2047 : v); }
        { uint32_t w = OUT - 64, o = rnd() % 400, q = rnd() % 400; w32(w, (32768u - 2 * o) << 16 | (32768u - 2 * q)); w32(w + 4, (32768u - 2 * q) << 16 | (32768u - 2 * o));
          arg[0] = RAW + 2 * (4640 * 8 + 68); arg[1] = 1 + rnd() % 8; arg[2] = w; both("fb_spot_look", F_LOOK, arg, 3, w, w + 8); }

        /* ---- a block, and its code */
        for (i = 0; i < 128; i++) {
            int x = t % 5 == 0 ? (int)(rnd() % 2041) - 1024 : t % 5 == 1 ? (i & 16 ? 1016 : -1024) : t % 5 == 2 ? (int)(rnd() % 9) - 700 : (i % 16) * 40 - 300 + (int)(rnd() % (t % 7 * 20 + 1));
            w16(OUT + 2u * (uint32_t)i, (uint32_t)x);
        }
        if (t % 2) for (i = 0; i < 64; i++) { int16_t p[2]; memcpy(p, a.ram + OUT + 4 * i, 4); w32(OUT + 4u * (uint32_t)i, ((uint32_t)p[1] << 16) + (uint32_t)p[0]); }
        {
            static const uint8_t zz[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
            uint32_t B = OUT + 0x1000, r[64];
            for (i = 0; i < 1024; i += 4) w32(B + (uint32_t)i, 0);
            for (i = 0; i < 64; i++) { r[i] = (i & 3 ? 16384u : 4096u) / (rnd() % (uint32_t)(t % 6 == 0 ? 2 : 24) + 1 + (uint32_t)(i >> 3) + (uint32_t)(i & 7)); a.ram[B + 392 + zz[i]] = (uint8_t)i; }
            for (i = 0; i < 32; i++) w32(B + 128 + 4u * (uint32_t)i, r[(i >> 3) * 16 + (i & 7)] | r[(i >> 3) * 16 + 8 + (i & 7)] << 16);
            arg[0] = OUT; arg[1] = B; arg[2] = t & 2;
            both("fb_dct", F_DCT, arg, 3, B + 384, B + 392);
            { uint32_t m[2]; memcpy(m, a.ram + B + 384, 8);
              for (i = 0; i < 64; i++) if (m[i >> 5] & 0x80000000u >> (i & 31) && memcmp(a.ram + B + 2 * i, b.ram + B + 2 * i, 2)) { printf("fb_dct: value %d differs\n", i); return 1; } }
            /* codes: made-up ones do as well as real ones here */
            for (k = 0; k < 2; k++) {
                uint32_t T = B + 0x1000 + 0x800 * (uint32_t)k, code[256];
                for (i = 0; i < 256; i++) { uint32_t size = (uint32_t)i & 15, l = 2 + rnd() % 14; code[i] = ((rnd() & ((1u << l) - 1)) << size) << 5 | (l + size); w32(T + 4u * (uint32_t)i, code[i]); }
                for (i = 0; i < 256; i++) { int v = (i & 15) - 8, m = v < 0 ? -v : v, size = 0; while (m >> size) size++; w32(T + 1024 + 4u * (uint32_t)((i & 15) * 16 + (i >> 4)), code[(i & 0xF0) + size] + ((uint32_t)(v < 0 ? v + (1 << size) - 1 : v) << 5)); }
            }
            w32(B + 0x800, B + 0x4000); w32(B + 0x804, t & 1 ? rnd() & 0xFFFF0000u : 0); w32(B + 0x808, t & 1 ? 1 + rnd() % 16 : 32);
            w32(B + 0x810, (uint32_t)((int)(rnd() % 2000) - 1000));
            arg[0] = B + 0x800; arg[1] = B; arg[2] = B + 0x810; arg[3] = B + 0x1000; arg[4] = B + 0x1800;
            both("fb_huff", F_HUFF, arg, 5, B + 0x800, B + 0x4800);
        }
    }
    for (i = 1; i < F_N; i++) if (count[i])
        printf("%-15s %6llu cases the same   C %8.0f cycles, assembly %8.0f\n", names[i], (unsigned long long)count[i],
               (double)cyc_c[i] / (double)count[i], (double)cyc_s[i] / (double)count[i]);
    return 0;
}
