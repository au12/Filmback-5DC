/*
 * film.c - reads a film recipe.
 *
 * A recipe is a text file: one KEY and its values a line, # for comments.
 * Filmback's own films (.FLM) and Soup Engine's (.fs) use the same words,
 * so either kind can be dropped on the card. docs/films.md lists the keys.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "fb_int.h"

const char *fb_error(int code)
{
    switch (code) {
    case FB_OK:        return "fine";
    case FB_STOPPED:   return "stopped";
    case FB_E_READ:    return "the raw can't be read";
    case FB_E_WRITE:   return "the card can't be written";
    case FB_E_NOTRAW:  return "not a Canon raw";
    case FB_E_LAYOUT:  return "not a raw from this camera";
    case FB_E_DAMAGED: return "the raw is damaged";
    case FB_E_RECIPE:  return "a mistake in the film's recipe";
    case FB_E_MEMORY:  return "not enough memory";
    }
    return "unknown";
}

typedef struct { const char *p, *end; int bad; } scan;

static int blank(int c) { return c == ' ' || c == '\t' || c == '\r'; }
static int up(int c)    { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static void skip(scan *s) { while (s->p < s->end && blank(*s->p)) s->p++; }

static int at_end(scan *s)
{
    skip(s);
    return s->p >= s->end || *s->p == '\n' || *s->p == '#';
}

/* A number, scaled: "0.5" with scale 100 is 50. Commas count as spaces. */
static int number(scan *s, int scale, int *out)
{
    int neg = 0, v = 0, digits = 0, div = 1;
    while (s->p < s->end && (blank(*s->p) || *s->p == ',')) s->p++;
    if (s->p < s->end && (*s->p == '-' || *s->p == '+')) neg = *s->p++ == '-';
    for (; s->p < s->end && *s->p >= '0' && *s->p <= '9'; s->p++, digits++)
        if (v < 100000) v = v * 10 + (*s->p - '0');
    v *= scale;
    if (s->p < s->end && *s->p == '.')
        for (s->p++; s->p < s->end && *s->p >= '0' && *s->p <= '9'; s->p++, digits++)
            if (div < scale) { div *= 10; v += (*s->p - '0') * scale / div; }
    if (!digits) { s->bad = 1; return 0; }
    *out = neg ? -v : v;
    return 1;
}

static void list(scan *s, int16_t *v, int n, int lo, int hi)
{
    int i, x;
    for (i = 0; i < n; i++) {
        if (!number(s, 1, &x)) return;
        v[i] = (int16_t)FB_CLAMP(x, lo, hi);
    }
}

static void curve(scan *s, fb_curve *c)
{
    int x, y;
    c->n = 0;
    while (!at_end(s)) {
        if (!number(s, 1, &x) || !number(s, 1, &y)) return;
        x = FB_CLAMP(x, 0, 255); y = FB_CLAMP(y, 0, 255);
        if (c->n == FB_CURVE_MAX || (c->n && x <= c->x[c->n - 1])) { s->bad = 1; return; }
        c->x[c->n] = (uint8_t)x; c->y[c->n] = (uint8_t)y; c->n++;
    }
    if (c->n == 1) s->bad = 1;
}

static void words(scan *s, char *out, int max)
{
    int n = 0;
    skip(s);
    while (s->p < s->end && *s->p != '\n' && *s->p != '\r') {
        if (n < max - 1) out[n++] = *s->p;
        s->p++;
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static int is(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

int fb_film_parse(const char *text, uint32_t len, fb_film *f, int *bad_line)
{
    scan s; int line = 1, x, i, skipping = 0, named = 0;

    memset(f, 0, sizeof *f);
    f->contrast = 100; f->sat = 100; f->sharp = 35;
    f->fade[0] = 41; f->fade[1] = 55;
    for (i = 0; i < 3; i++) f->layers[i][i] = f->mix[i][i] = 100;
    f->accent2[0] = f->accent2[1] = f->accent2[2] = 235;
    f->accent3[0] = 206; f->accent3[1] = f->accent3[2] = 40;
    f->accent[0] = 230; f->accent[1] = 160; f->accent[2] = 60;
    for (i = 0; i < 6; i++) f->hue_sat[i] = f->hue_lum[i] = 100;
    f->hal_tint[0] = 255; f->hal_tint[1] = 80; f->hal_tint[2] = 40;
    f->hal_thresh = 232; f->hal_radius = 26;
    f->bw_mix[0] = 30; f->bw_mix[1] = 59; f->bw_mix[2] = 11;
    if (bad_line) *bad_line = 0;

    s.p = text; s.end = text + len; s.bad = 0;
    while (s.p < s.end) {
        char key[16]; int n = 0;
        skip(&s);
        while (s.p < s.end && !blank(*s.p) && *s.p != '\n' && *s.p != '#') {
            if (n < 15) key[n++] = (char)up(*s.p);
            s.p++;
        }
        key[n] = 0;

        if (key[0] == '[') skipping = is(key, "[RAW]");
        else if (!n || skipping) { }
        else if (is(key, "NAME")) { words(&s, f->name, FB_NAME_MAX); named = f->name[0] != 0; }
        else if (is(key, "DESC")) words(&s, f->desc, FB_DESC_MAX);
        else if (is(key, "MAKER")) words(&s, f->maker, FB_NAME_MAX);
        else if (is(key, "ISO"))   { if (number(&s, 1, &x)) f->iso = (uint16_t)FB_CLAMP(x, 0, 12800); }
        else if (is(key, "KIND")) {
            static const char *const w[] = { "NEGATIVE", "SLIDE", "BW", "CINE" };
            char v[16];
            words(&s, v, sizeof v);
            for (i = 0; v[i]; i++) v[i] = (char)up(v[i]);
            for (i = 0; i < 4; i++) if (is(v, w[i])) f->kind = (uint8_t)i;
        }
        else if (is(key, "LABEL")) { if (number(&s, 1, &x)) f->label = (uint8_t)FB_CLAMP(x, 0, FB_LABELS - 1); }
        else if (is(key, "WORDS")) words(&s, f->words, FB_WORDS_MAX);
        else if (is(key, "ACCENT") || is(key, "ACCENT2") || is(key, "ACCENT3")) {
            uint8_t *to = !key[6] ? f->accent : key[6] == '2' ? f->accent2 : f->accent3;
            int16_t a[3];
            for (i = 0; i < 3; i++) a[i] = to[i];
            list(&s, a, 3, 0, 255);
            for (i = 0; i < 3; i++) to[i] = (uint8_t)a[i];
        }
        else if (is(key, "WB")) {
            static const char *const w[] = { "AS_SHOT", "DAYLIGHT", "SHADE", "CLOUDY",
                                             "TUNGSTEN", "FLUORESCENT", "FLASH" };
            char v[16];
            words(&s, v, sizeof v);
            for (i = 0; v[i]; i++) v[i] = (char)up(v[i]);
            for (i = 0; i < 7; i++) if (is(v, w[i])) f->wb = (uint8_t)i;
        }
        else if (is(key, "EXPOSURE"))   { if (number(&s, 100, &x)) f->exposure = (int16_t)FB_CLAMP(x, -300, 300); }
        else if (is(key, "CONTRAST"))   list(&s, &f->contrast, 1, 40, 200);
        else if (is(key, "CURVE"))      curve(&s, &f->curve[0]);
        else if (is(key, "CURVE_R"))    curve(&s, &f->curve[1]);
        else if (is(key, "CURVE_G"))    curve(&s, &f->curve[2]);
        else if (is(key, "CURVE_B"))    curve(&s, &f->curve[3]);
        else if (is(key, "LAYERS") || is(key, "MIX")) {
            /* gray stays gray: what each layer gets has to add up */
            int16_t (*m)[3] = key[0] == 'L' ? f->layers : f->mix;
            for (i = 0; i < 3; i++) {
                int sum;
                list(&s, m[i], 3, -200, 300);
                sum = m[i][0] + m[i][1] + m[i][2];
                if (sum < 20) s.bad = 1;
            }
        }
        else if (is(key, "FADE"))       list(&s, f->fade, 2, -50, 100);
        else if (is(key, "SAT"))        list(&s, &f->sat, 1, 0, 400);
        else if (is(key, "HUE_SAT"))    list(&s, f->hue_sat, 6, 0, 400);
        else if (is(key, "HUE_ROT"))    list(&s, f->hue_rot, 6, -120, 120);
        else if (is(key, "HUE_LUM"))    list(&s, f->hue_lum, 6, 0, 400);
        else if (is(key, "SPLIT_SH"))   list(&s, f->split_sh, 3, -255, 255);
        else if (is(key, "SPLIT_HI"))   list(&s, f->split_hi, 3, -255, 255);
        else if (is(key, "HALATION")) {
            int16_t h[3] = { 0, 232, 14 };
            list(&s, h, 3, 0, 400);
            f->hal_amount = h[0]; f->hal_thresh = (int16_t)FB_CLAMP(h[1], 0, 254);
            f->hal_radius = (int16_t)FB_CLAMP(h[2], 1, 64);
        }
        else if (is(key, "HAL_TINT"))   list(&s, f->hal_tint, 3, 0, 255);
        else if (is(key, "GRAIN"))      { if (number(&s, 1, &x)) f->grain = (int16_t)FB_CLAMP(x, 0, 100); }
        else if (is(key, "GRAIN_SIZE")) { if (number(&s, 1, &x)) f->grain_size = (int16_t)FB_CLAMP(x, 0, 100); }
        else if (is(key, "SHARP"))      list(&s, &f->sharp, 1, 0, 100);
        else if (is(key, "BW"))         { f->bw = 1; if (!at_end(&s)) list(&s, f->bw_mix, 3, -200, 300); }

        if (s.bad) { if (bad_line) *bad_line = line; return FB_E_RECIPE; }
        while (s.p < s.end && *s.p != '\n') s.p++;
        if (s.p < s.end) s.p++;
        line++;
    }
    if (!named) return FB_E_RECIPE;
    return FB_OK;
}
