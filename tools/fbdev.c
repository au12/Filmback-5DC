/*
 * fbdev.c - Filmback's film engine on a computer: the same code that runs
 * in the camera, on files.
 *
 *     fbdev FILM.film IN.CR2 OUT.JPG [--ev 0.3] [--auto] [--quality 92]
 *           [--wb camera|film] [--no-grain] [--no-glow] [--seed N]
 *           [--stamp 1|2|3]
 *     fbdev FILM.film IN.CR2 OUT.PPM --look W H    the contact sheet's small picture
 *     fbdev FILM.film IN.CR2 OUT.YUV --view        the same for the whole screen, 384 x 256: brightness, then the two colors
 *     fbdev --info IN.CR2
 *     fbdev --check FILM.film ...
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../engine/filmback.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct { FILE *in, *out; } files;

static void start(void *ctx, fb_job *j)
{
    files *f = ctx; FILE *h = j->file == FB_FILE_RAW ? f->in : f->out;
    if (!h || fseek(h, (long)j->off, SEEK_SET)) { j->got = -1; return; }
    j->got = (int32_t)(j->write ? fwrite(j->buf, 1, j->len, h) : fread(j->buf, 1, j->len, h));
}
static void finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }
static int  tick(void *ctx, int done, int total) { (void)ctx; (void)done; (void)total; return 0; }

static char *slurp(const char *p, uint32_t *n)
{
    FILE *f = fopen(p, "rb"); char *b; long k;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); k = ftell(f); rewind(f);
    b = malloc((size_t)k + 1);
    *n = (uint32_t)fread(b, 1, (size_t)k, f); fclose(f);
    return b;
}

static int load(const char *path, fb_film *film)
{
    uint32_t n; int line, rc; char *t = slurp(path, &n);
    if (!t) { fprintf(stderr, "fbdev: cannot read %s\n", path); return 1; }
    rc = fb_film_parse(t, n, film, &line); free(t);
    if (rc) { fprintf(stderr, "fbdev: %s: %s", path, fb_error(rc)); if (line) fprintf(stderr, " on line %d", line); fputc('\n', stderr); }
    return rc;
}

int main(int argc, char **argv)
{
    static fb_tables tab; static fb_film film; fb_work w; fb_opts o; fb_result r; files f = { 0, 0 };
    fb_io io; int i, rc; clock_t c; struct timespec a, b; const char *proof_to = NULL; int look_w = 0, look_h = 0, view = 0; const char *large_to = NULL;
    memset(&io, 0, sizeof io);
    io.ctx = &f; io.start = start; io.finish = finish; io.tick = tick;
    memset(&o, 0, sizeof o); o.quality = 92; o.software = "Filmback";

    if (argc >= 3 && !strcmp(argv[1], "--check")) {
        for (rc = 0, i = 2; i < argc; i++) {
            if (load(argv[i], &film) || fb_film_bake(&film, fb_matrix_5d, &tab)) { rc = 1; continue; }
            printf("%-20s %s\n", film.name, film.desc);
        }
        return rc;
    }
    if (argc >= 3 && !strcmp(argv[1], "--info")) {
        uint8_t *s = malloc(FB_CHUNK); fb_raw q;
        f.in = fopen(argv[2], "rb");
        rc = fb_raw_info(&io, s, 0, &q);
        printf("%s: %s, %s, %dx%d, print %dx%d from %d,%d, ISO %d, balance %d %d %d %d, small picture %dx%d\n",
               argv[2], fb_error(rc), q.model, q.width, q.height, q.out_w, q.out_h, q.left, q.top, q.iso,
               q.wb[0], q.wb[1], q.wb[2], q.wb[3], q.small_w, q.small_h);
        free(s);
        return rc;
    }
    if (argc < 4) { fprintf(stderr, "usage: fbdev FILM IN.CR2 OUT.JPG [options]\n"); return 2; }
    for (i = 4; i < argc; i++) {
        const char *n = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(argv[i], "--ev")) o.ev = (int16_t)(atof(n) * 100), i++;
        else if (!strcmp(argv[i], "--quality")) o.quality = (uint8_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--seed")) o.seed = (uint32_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--wb")) o.wb = n[0] == 'f', i++;
        else if (!strcmp(argv[i], "--auto")) o.auto_ev = 1;
        else if (!strcmp(argv[i], "--no-grain")) o.no_grain = 1;
        else if (!strcmp(argv[i], "--no-glow")) o.no_glow = 1;
        else if (!strcmp(argv[i], "--stamp")) o.stamp = (uint8_t)atoi(n), i++;
        else if (!strcmp(argv[i], "--look") && i + 2 < argc) look_w = atoi(n), look_h = atoi(argv[i + 2]), i += 2;
        else if (!strcmp(argv[i], "--view")) view = 1, look_w = 384, look_h = 256;
        else if (!strcmp(argv[i], "--no-thumb")) o.no_thumb = 1;
        else if (!strcmp(argv[i], "--note")) o.note = n, i++;
        else if (!strcmp(argv[i], "--proof")) {         /* the small copy the camera's screen gets, as a .pgm */
            proof_to = n; i++;
            o.proof = malloc(240 * 160 * 3 / 2); o.proof_w = 240; o.proof_h = 160;
        }
        else if (!strcmp(argv[i], "--large")) {         /* and the larger one, as it lies on the card */
            large_to = n; i++;
            o.large = malloc(384 * 256 * 3 / 2); o.large_w = 384; o.large_h = 256;
        }
        else { fprintf(stderr, "fbdev: unknown option %s\n", argv[i]); return 2; }
    }
    if (load(argv[1], &film)) return 1;
    if ((rc = fb_film_bake(&film, fb_matrix_5d, &tab)) != 0) { fprintf(stderr, "fbdev: %s\n", fb_error(rc)); return 1; }
    f.in = fopen(argv[2], "rb"); f.out = fopen(argv[3], "wb+");
    if (!f.in || !f.out) { fprintf(stderr, "fbdev: cannot open the files\n"); return 1; }
    w.uncached = 0;
    for (i = 0; i < FB_M_PARTS; i++) {
        w.part[i] = aligned_alloc(32, (fb_need(i) + 31) & ~31u);
        memset(w.part[i], 0xA7, fb_need(i));            /* as on the camera: it holds rubbish */
    }
    if (look_w) {
        uint8_t *q = malloc((size_t)(look_w * look_h * 3)), rgb[3]; fb_raw raw;
        rc = fb_look(&w, &io, &tab, &o, &raw, look_w, look_h, view, q);
        if (view) {
            if (!rc) fwrite(q, 1, (size_t)(look_w * look_h * 3 / 2), f.out);
            look_w = 0;
        } else fprintf(f.out, "P6\n%d %d\n255\n", look_w, look_h);
        for (i = 0; !rc && i < look_w * look_h; i++) {
            int y = q[i * 3], u = q[i * 3 + 1] - 128, v = q[i * 3 + 2] - 128, k, t[3];
            t[0] = y + ((359 * v) >> 8); t[1] = y - ((88 * u + 183 * v) >> 8); t[2] = y + ((454 * u) >> 8);
            for (k = 0; k < 3; k++) rgb[k] = (uint8_t)(t[k] < 0 ? 0 : t[k] > 255 ? 255 : t[k]);
            fwrite(rgb, 1, 3, f.out);
        }
        fclose(f.out); free(q);
        if (rc) { fprintf(stderr, "fbdev: %s\n", fb_error(rc)); remove(argv[3]); }
        return rc;
    }
    c = clock(); clock_gettime(CLOCK_MONOTONIC, &a);
    rc = fb_develop(&w, &io, &tab, &o, &r);
    clock_gettime(CLOCK_MONOTONIC, &b); (void)c;
    fclose(f.out);
    if (proof_to) {
        FILE *g = fopen(proof_to, "wb");
        if (g) { fprintf(g, "P5\n240 240\n255\n"); fwrite(o.proof, 1, 240 * 240, g); fclose(g); }
        free(o.proof);
    }
    if (large_to) {
        FILE *g = fopen(large_to, "wb");
        if (g) { fwrite(o.large, 1, 384 * 256 * 3 / 2, g); fclose(g); }
        free(o.large);
    }
    printf("%s: %s, stage %d, %s, %.2f MB, black %d %d %d %d, ev %+.2f, check %08X, %.2f s\n", argv[3], fb_error(rc), r.stage, film.name,
           r.bytes / 1e6, r.black[0], r.black[1], r.black[2], r.black[3], r.ev / 100.0, r.check,
           (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9);
    if (rc) remove(argv[3]);
    for (i = 0; i < FB_M_PARTS; i++) free(w.part[i]);
    return rc;
}
