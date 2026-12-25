/*
 * films.c - the film recipes in FILMBACK/FILMS.
 *
 * Any .FLM or .FS file in there is a film. ORDER.TXT, if it is there, says
 * which come first, one file name a line; the others follow by name.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define FOLDER DIR "/FILMS/"

film_card film[FILMS];
int films;

static char text[6144];

static int each(void *ctx, const struct fio_file *f)
{
    int n = len(f->name), i;
    (void)ctx;
    /* A Mac leaves ._NAME.FLM beside every file it copies. The camera may
     * see that as _NAME~1.FLM. */
    if ((f->mode & 0x10) || n < 5 || n >= FILE_NAME || f->name[0] == '.' || f->name[0] == '_' || films == FILMS) return 1;
    if (compare(f->name + n - 4, ".FLM") && compare(f->name + n - 3, ".FS")) return 1;
    for (i = 0; i < films; i++) if (!compare(film[i].file, f->name)) return 1;
    copy(film[films].file, f->name, FILE_NAME);
    film[films].name[0] = 0;
    films++;
    return 1;
}

int film_read(const char *file, fb_film *f, int *line)
{
    char path[48]; int n;
    put(path, sizeof path, "%s%s", FOLDER, file);
    n = card_read(path, text, sizeof text);
    if (n < 0) return FB_E_READ;
    return fb_film_parse(text, (uint32_t)n, f, line);
}

static int step(int v, int lo, int hi) { v = (v - lo) * 4 / (hi - lo) + 1; return v < 1 ? 1 : v > 5 ? 5 : v; }

/* What the shelf says about it, in steps of one to five. */
static void describe(film_card *c, const fb_film *f)
{
    int slope = 100, i;
    const fb_curve *k = &f->curve[0];
    if (k->n > 1) {
        /* how steep the middle of the curve is */
        int v[2];
        for (i = 0; i < 2; i++) {
            int x = i ? 160 : 90, m = 1;
            while (m < k->n - 1 && k->x[m] < x) m++;
            v[i] = k->y[m - 1] + (k->y[m] - k->y[m - 1]) * (x - k->x[m - 1]) / (k->x[m] - k->x[m - 1]);
        }
        slope = (v[1] - v[0]) * 100 / 70;
    }
    c->contrast = (uint8_t)step(slope * f->contrast / 100, 70, 145);
    c->bw = f->bw;
    c->color = (uint8_t)(f->bw || !f->sat ? 0 : step(f->sat, 55, 145));
    c->grain = (uint8_t)(f->grain ? step(f->grain, 6, 60) : 0);
    c->glow = (uint8_t)(f->hal_amount >= 60 ? 2 : f->hal_amount > 0);
}

void films_load(void)
{
    static fb_film f; int i, k, n, placed = 0;
    films = 0;
    if (card_list(FOLDER, each, NULL) < 0) { note("no films on the card"); return; }

    /* by name ... */
    for (i = 1; i < films; i++)
        for (k = i; k > 0 && compare(film[k - 1].file, film[k].file) > 0; k--) {
            char t[FILE_NAME];
            memcpy(t, film[k].file, FILE_NAME); memcpy(film[k].file, film[k - 1].file, FILE_NAME); memcpy(film[k - 1].file, t, FILE_NAME);
        }
    /* ... but first the ones in ORDER.TXT */
    n = card_read(FOLDER "ORDER.TXT", text, sizeof text - 1);
    for (i = 0; i < n; ) {
        char want[FILE_NAME]; int m = 0;
        for (; i < n && text[i] != '\n'; i++) if ((text[i] > ' ' || (m && text[i] == ' ')) && m < FILE_NAME - 1) want[m++] = text[i];
        while (m && want[m - 1] == ' ') m--;
        i++; want[m] = 0;
        for (k = placed; m && k < films; k++) if (!compare(film[k].file, want)) {
            memcpy(want, film[k].file, FILE_NAME);
            for (; k > placed; k--) memcpy(film[k].file, film[k - 1].file, FILE_NAME);
            memcpy(film[placed++].file, want, FILE_NAME);
            break;
        }
    }

    for (i = 0; i < films; ) {
        int line = 0, rc = film_read(film[i].file, &f, &line);
        if (rc) {
            note("%s left out: %s, line %d", film[i].file, fb_error(rc), line);
            for (k = i; k < films - 1; k++) memcpy(film[k].file, film[k + 1].file, FILE_NAME);
            films--;
            continue;
        }
        copy(film[i].name, f.name, FB_NAME_MAX);
        copy(film[i].desc, f.desc, FB_DESC_MAX);
        copy(film[i].maker, f.maker, FB_NAME_MAX);
        memcpy(film[i].accent, f.accent, 3); memcpy(film[i].accent2, f.accent2, 3); memcpy(film[i].accent3, f.accent3, 3);
        copy(film[i].words, f.words, FB_WORDS_MAX);
        film[i].label = f.label; film[i].kind = f.bw ? FB_BW : f.kind; film[i].iso = f.iso;
        describe(&film[i], &f);
        i++;
    }
    note("%d films", films);
}

int film_find(const char *file)
{
    int i;
    for (i = 0; i < films; i++) if (!compare(film[i].file, file)) return i;
    return -1;
}
