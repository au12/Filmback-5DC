/*
 * armbench.c - runs the engine's ARM build on the emulated processor.
 *
 *     armbench PROGRAM.elf FILM IN.CR2 OUT.JPG [--profile] [--dcache KB]
 *              [--icache KB] [--fill CYCLES] [--ev N] [--no-grain] [--lines FILE]
 *
 * Prints what a frame costs in processor time. Reading and writing files is
 * free here; the virtual camera (vcam/) charges for that.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../vcam/cpu.h"
#include "../engine/filmback.h"

#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t a, n; char name[56]; uint64_t cyc; } sym;
static sym *sy; static int nsy;

static int by_cost(const void *a, const void *b) { uint64_t x = ((const sym *)a)->cyc, y = ((const sym *)b)->cyc; return x > y ? -1 : x < y; }
static int by_addr(const void *a, const void *b) { uint32_t x = ((const sym *)a)->a, y = ((const sym *)b)->a; return x < y ? -1 : x > y; }

static uint8_t *slurp(const char *p, long *n)
{
    FILE *f = fopen(p, "rb"); uint8_t *b;
    if (!f) { fprintf(stderr, "armbench: cannot read %s\n", p); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f);
    b = malloc((size_t)*n + 1); if (fread(b, 1, (size_t)*n, f) != (size_t)*n) exit(2);
    fclose(f); return b;
}

static uint32_t load_elf(cpu *c, const uint8_t *b)
{
    const Elf32_Ehdr *h = (const void *)b; const Elf32_Phdr *p = (const void *)(b + h->e_phoff);
    const Elf32_Shdr *s = (const void *)(b + h->e_shoff); int i, k;
    for (i = 0; i < h->e_phnum; i++) if (p[i].p_type == PT_LOAD) memcpy(c->ram + p[i].p_vaddr, b + p[i].p_offset, p[i].p_filesz);
    for (i = 0; i < h->e_shnum; i++) if (s[i].sh_type == SHT_SYMTAB) {
        const Elf32_Sym *q = (const void *)(b + s[i].sh_offset); const char *str = (const char *)b + s[s[i].sh_link].sh_offset;
        int n = (int)(s[i].sh_size / sizeof *q);
        sy = calloc((size_t)n, sizeof *sy);
        for (k = 0; k < n; k++) if (ELF32_ST_TYPE(q[k].st_info) == STT_FUNC || (ELF32_ST_TYPE(q[k].st_info) == STT_NOTYPE && q[k].st_shndx < 0xF000 && q[k].st_name && str[q[k].st_name] != '$' && str[q[k].st_name] != '_')) {
            sy[nsy].a = q[k].st_value & ~1u; snprintf(sy[nsy].name, sizeof sy->name, "%s", str + q[k].st_name); nsy++;
        }
        qsort(sy, (size_t)nsy, sizeof *sy, by_addr);
        for (k = 0; k < nsy; k++) sy[k].n = (k + 1 < nsy ? sy[k + 1].a : 0xA00000) - sy[k].a;
    }
    return h->e_entry;
}

int main(int argc, char **argv)
{
    cpu c; cpu_timing t = cpu_timing_default; long nelf, nfilm, nraw; uint8_t *elf, *film, *raw, *out; long nout = 0;
    int i, k, prof = 0, rc; const char *lines = NULL, *misses = NULL; fb_opts o; uint64_t mark[4] = { 0 };
    uint32_t opt32[8];
    if (argc < 5) { fprintf(stderr, "usage: armbench PROGRAM FILM IN OUT [options]\n"); return 2; }
    memset(&o, 0, sizeof o); o.quality = 92;
    for (i = 5; i < argc; i++) {
        const char *n = i + 1 < argc ? argv[i + 1] : "0";
        if (!strcmp(argv[i], "--profile")) prof = 1;
        else if (!strcmp(argv[i], "--dcache")) t.dcache_kb = atoi(n), i++;
        else if (!strcmp(argv[i], "--icache")) t.icache_kb = atoi(n), i++;
        else if (!strcmp(argv[i], "--fill")) t.line_fill = atoi(n), i++;
        else if (!strcmp(argv[i], "--lines")) lines = n, prof = 1, i++;
        else if (!strcmp(argv[i], "--misses")) misses = n, i++;
        else if (!strcmp(argv[i], "--ev")) o.ev = (int16_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--quality")) o.quality = (uint8_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--stamp")) o.stamp = (uint8_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--auto")) o.auto_ev = 1;
        else if (!strcmp(argv[i], "--no-grain")) o.no_grain = 1;
        else if (!strcmp(argv[i], "--no-glow")) o.no_glow = 1;
    }
    if (cpu_init(&c, &t)) return 2;
    elf = slurp(argv[1], &nelf); film = slurp(argv[2], &nfilm); raw = slurp(argv[3], &nraw); out = calloc(1, 64 << 20);
    load_elf(&c, elf);
    memset(c.ram + 0x220000, 0xA7, 0x500000);           /* the memory it gets holds rubbish, as on the camera */
    memcpy(c.ram + 0x200000, film, (size_t)nfilm);
    /* fb_opts as the ARM compiler lays it out */
    memset(opt32, 0, sizeof opt32);
    memcpy(opt32, &o, 8); opt32[2] = o.seed;
    ((uint8_t *)opt32)[0] = (uint8_t)o.ev; ((uint8_t *)opt32)[1] = (uint8_t)(o.ev >> 8);
    memcpy(c.ram + 0x210000, opt32, sizeof opt32);
    c.mode = 0x13;
    c.r[0] = 0x200000; c.r[1] = (uint32_t)nfilm; c.r[2] = 0x210000; c.r[3] = 0x300000;
    c.r[13] = 0x2F0000; c.r[14] = 0xFFFF0000u;
    memcpy(&c.r[15], c.ram + 0x980000, 4);
    if (misses) c.miss_map = calloc(VCAM_RAM_BYTES >> 5, 4);
    if (prof) { c.prof_lo = 0x980000; c.prof_hi = 0xA00000; c.prof = calloc((c.prof_hi - c.prof_lo) >> 2, 8); }
    for (;;) {
        int why = cpu_run(&c, c.cyc + 1000000000ull);
        if (why == CPU_FAULT) { fprintf(stderr, "armbench: %s\n", c.fault); return 1; }
        if (why != CPU_ROM) continue;
        if (c.r[15] == 0xFFFF0000u) break;
        k = (int)((c.r[15] - 0xFFF00000u) / 16);
        if (k == 1 || k == 2) {
            uint32_t off = c.r[0], n = c.r[2]; uint8_t *p = cpu_dma(&c, c.r[1], n);
            if (!p) { fprintf(stderr, "armbench: transfer outside memory\n"); return 1; }
            if (k == 1) { if ((long)off >= nraw) n = 0; else if ((long)(off + n) > nraw) n = (uint32_t)(nraw - (long)off); memcpy(p, raw + off, n); }
            else { memcpy(out + off, p, n); if ((long)(off + n) > nout) nout = (long)(off + n); }
            c.r[0] = n;
        } else if (k == 4) {
            mark[c.r[0] & 3] = c.cyc;
        }
        c.r[15] = c.r[14];
    }
    rc = (int)c.r[0];
    { FILE *f = fopen(argv[4], "wb"); if (f) { fwrite(out, 1, (size_t)nout, f); fclose(f); } }
    printf("%s: result %d, bake %.1f M, develop %.1f M cycles = %.1f a pixel, %.2f s at 133 MHz (d-miss %.2f M, i-miss %.2f M, insns %.1f M)\n",
           argv[4], rc, (double)(mark[1] - mark[0]) / 1e6, (double)(mark[2] - mark[1]) / 1e6, (double)(mark[2] - mark[1]) / (4368.0 * 2912),
           (double)(mark[2] - mark[1]) / 133e6, (double)c.dc_miss / 1e6, (double)c.ic_miss / 1e6, (double)c.insns / 1e6);
    if (misses) { FILE *f = fopen(misses, "w"); uint32_t a; for (a = 0; a < VCAM_RAM_BYTES >> 5; a++) if (c.miss_map[a]) fprintf(f, "%x %u\n", a << 5, c.miss_map[a]); fclose(f); }
    if (prof) {
        uint64_t tot = 0; uint32_t a;
        for (i = 0; i < nsy; i++) { for (a = sy[i].a; a < sy[i].a + sy[i].n && a < c.prof_hi; a += 4) if (a >= c.prof_lo) sy[i].cyc += c.prof[(a - c.prof_lo) >> 2]; tot += sy[i].cyc; }
        if (lines) { FILE *f = fopen(lines, "w"); for (a = c.prof_lo; a < c.prof_hi; a += 4) if (c.prof[(a - c.prof_lo) >> 2]) fprintf(f, "%x %llu\n", a, (unsigned long long)c.prof[(a - c.prof_lo) >> 2]); fclose(f); }
        qsort(sy, (size_t)nsy, sizeof *sy, by_cost);
        for (i = 0; i < nsy && i < 16 && sy[i].cyc; i++)
            printf("  %8.1f M  %5.1f%%  %6.2f a pixel  %s\n", (double)sy[i].cyc / 1e6, 100.0 * (double)sy[i].cyc / (double)tot, (double)sy[i].cyc / (4368.0 * 2912), sy[i].name);
    }
    return rc;
}
