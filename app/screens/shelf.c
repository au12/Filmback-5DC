/*
 * shelf.c - the film shelf: every film on the card, as cartridges that turn to
 * face you, and what the one in front is like.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int shelf_for;
static int at;                          /* which one; it may run past the end: film_at() */
static int seen;                        /* where the shelf is, 256 to a film: it glides to at */
static int pull;                        /* the film comes out of the chosen one */

static int film_at(int i) { int n = MAX(films, 1); return ((i % n) + n) % n; }

static void meter(int x, int y, const char *what, int v, int color)
{
    int i;
    d_text(x, y, F_SMALL, MIST, what);
    for (i = 0; i < 5; i++) d_box(x + 116 + i * 24, y - 8, 19, 7, i < v ? color : SLATE);
}

/* One cartridge; off: how far from the middle, 256 to a place. */
static void place(int i, int off)
{
    int away = off < 0 ? -off : off, h = 150 - away * 50 / 256;
    d_can(178 + off * 146 / 256 - can_width(h) / 2, 174 - h + away * 6 / 256, h, &film[film_at(i)], ((i % CANS) + CANS) % CANS, off, i == at && pull ? pull * 26 : 0);
}

static void draw(void)
{
    static const uint8_t color_of[CANS] = { ACCENT, SKY, MOSS };
    const film_card *f = &film[film_at(at)]; int i, k, near, color; char t[16];
    d_clear(BLACK);
    if (!films) {
        d_text(24, 52, F_TITLE, WHITE, "No films on this card");
        d_wrap(24, 84, 660, F_BODY, MIST, "They belong in the folder FILMBACK/FILMS. Copy the card" S_QUOTE "s files from the download again.", 4);
        return;
    }
    /* a third of the way each time; a long way takes no longer */
    i = at * 256 - seen;
    if (i > 640) seen = at * 256 - 640;
    if (i < -640) seen = at * 256 + 640;
    i = at * 256 - seen;
    if (i > -12 && i < 12) seen = at * 256; else { seen += i * 2 / 5; ui_soon(); }

    /* the ones behind first */
    near = (seen + 128 + 256 * 1024) / 256 - 1024;
    for (k = 1; k >= 0; k--) for (i = near - k; i <= near + k; i += 2 * k + !k) if (films > 2 || i == near) place(i, i * 256 - seen);

    color = color_of[((at % CANS) + CANS) % CANS];
    if (at != near) d_color(color, f->accent);
    d_text(400, 28, F_SMALL, GRAY, f->maker);
    d_name(400, 56, 296, f->name);
    d_wrap(400, 78, 300, F_BODY, MIST, f->desc, 3);
    meter(400, 142, "Contrast", f->contrast, color);
    if (f->bw) d_text(400, 160, F_SMALL, MIST, "Black and white"); else meter(400, 160, "Color", f->color, color);
    if (f->grain) meter(400, 178, "Grain", f->grain, color); else d_text(400, 178, F_SMALL, MIST, "No grain");
    if (f->glow > 1) d_text(400, 196, F_SMALL, MIST, "Bright lights glow");

    /* where on the shelf */
    for (i = 0; i < films; i++) d_box(24 + i * 330 / films, 196, MAX(330 / films - 4, 3), 4, i == film_at(at) ? color : COAL);
    put(t, sizeof t, "%d of %d", film_at(at) + 1, films);
    d_right(696, 226, F_SMALL, GRAY, t);
    d_text(24, 226, F_SMALL, GRAY, "Turn a dial to choose. SET takes it.");

    if (pull && seen == at * 256) {
        if (pull++ < 7) { ui_soon(); return; }
        pull = 0;
        ui_go(&load_film);
    }
}

static void key(int k)
{
    if (pull) return;
    if (k == K_PREV || k == K_UP) at--;
    else if (k == K_NEXT || k == K_DOWN) at++;
    else if (k == K_BACK || k == K_LEFT) ui_back();
    else if ((k == K_SET || k == K_RIGHT) && films) {
        roll r; const char *file = film[film_at(at)].file;
        copy(st.set.film, file, FILE_NAME);
        if (shelf_for && roll_get(shelf_for, &r)) {     /* the same roll on another film */
            copy(r.film, file, FILE_NAME);
            roll_put(&r); state_save();
            ui_back();
        } else pull = 1;
    }
}

static void enter(void)
{
    roll r; int i;
    at = film_at(at); pull = 0;
    i = film_find(shelf_for && roll_get(shelf_for, &r) ? r.film : st.set.film);
    if (i >= 0) at = i;
    seen = at * 256 - 300;              /* it turns up */
}

const screen shelf = { enter, draw, key, NULL };
