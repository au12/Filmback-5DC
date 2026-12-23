/*
 * shelf.c - the film shelf: every film on the card, and what it is like.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int shelf_for;
static int at, top;
#define ROWS 7

static void meter(int x, int y, const char *what, int v)
{
    int i;
    d_text(x, y, F_SMALL, MIST, what);
    for (i = 0; i < 5; i++) d_box(x + 132 + i * 24, y - 8, 19, 7, i < v ? ACCENT : SLATE);
}

static void draw(void)
{
    int i; const film_card *f = &film[at];
    d_clear(BLACK);
    if (!films) {
        d_text(24, 52, F_TITLE, WHITE, "No films on this card");
        d_wrap(24, 84, 660, F_BODY, MIST, "They belong in the folder FILMBACK/FILMS. Copy the card" S_QUOTE "s files from the download again.", 4);
        return;
    }
    d_accent(f->accent);
    if (at < top) top = at;
    if (at >= top + ROWS) top = at - ROWS + 1;
    for (i = 0; i < ROWS && top + i < films; i++) {
        int y = 14 + i * 30, on = top + i == at;
        if (on) d_round(12, y, 312, 28, 5, COAL);
        if (on) d_box(12, y + 5, 5, 18, ACCENT);
        d_text(28, y + 20, F_BODY, on ? WHITE : GRAY, film[top + i].name);
    }
    if (top) d_box(160, 8, 18, 2, SLATE);
    if (top + ROWS < films) d_box(160, 228, 18, 2, SLATE);

    /* the box: the film's color above, what it is like below */
    d_round(344, 14, 352, 212, 6, COAL);
    d_round(344, 14, 352, 60, 6, ACCENT);
    d_box(344, 40, 352, 100, ACCENT);
    d_text(368, 48, d_width(F_TITLE, f->name) > 310 ? F_HEAD : F_TITLE, BLACK, f->name);
    if (len(f->desc) > 46) d_wrap(368, 70, 306, F_SMALL, BLACK, f->desc, 4);
    else d_wrap(368, 72, 306, F_BODY, BLACK, f->desc, 3);
    meter(368, 161, "Contrast", f->contrast);
    if (f->bw) d_text(368, 179, F_SMALL, MIST, "Black and white"); else meter(368, 179, "Color", f->color);
    if (f->grain) meter(368, 197, "Grain", f->grain); else d_text(368, 197, F_SMALL, MIST, "No grain");
    if (f->glow) d_text(368, 215, F_SMALL, MIST, "Bright lights glow");
}

static void key(int k)
{
    if (k == K_PREV || k == K_UP) at = (at + films - 1) % MAX(films, 1);
    else if (k == K_NEXT || k == K_DOWN) at = (at + 1) % MAX(films, 1);
    else if (k == K_BACK || k == K_LEFT) ui_back();
    else if ((k == K_SET || k == K_RIGHT) && films) {
        roll r;
        copy(st.set.film, film[at].file, FILE_NAME);
        if (shelf_for && roll_get(shelf_for, &r)) {     /* the same roll on another film */
            copy(r.film, film[at].file, FILE_NAME);
            roll_put(&r); state_save();
            ui_back();
        } else ui_go(&load_film);
    }
}

static void enter(void)
{
    roll r; int i;
    if (at >= films) at = 0;
    i = film_find(shelf_for && roll_get(shelf_for, &r) ? r.film : st.set.film);
    if (i >= 0) at = i;
}

const screen shelf = { enter, draw, key, NULL };
