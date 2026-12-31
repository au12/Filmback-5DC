/*
 * prints.c - leafing through a developed roll.
 *
 * Canon's playback doesn't look into the prints' folder, so the lab keeps a
 * small copy of every print for this screen.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

int prints_of;
static int at, first, many;

static void draw(void)
{
    roll r; char t[64], name[14]; int x, f;
    if (!roll_get(prints_of, &r)) { d_clear(BLACK); return; }
    if (lab_busy() || !many) {
        d_clear(BLACK);
        put(t, sizeof t, "Roll %d", r.number);
        d_text(24, 26, F_HEAD, WHITE, t);
        d_wrap(24, 60, 660, F_BODY, MIST, many ? "The darkroom is busy. Come back when it is done." : "The raws are gone, so Filmback can" S_QUOTE "t show the prints. They are still on the card.", 3);
        return;
    }
    big_draw(0);
    f = film_find(r.film);
    put(t, sizeof t, "%d / %d", at + 1, many);
    x = d_text(24, BIG_LINE, F_BODY, WHITE, t);
    d_text(MAX(x + 28, 140), BIG_LINE, F_SMALL, WHITE, f >= 0 ? film[f].name : r.film);
    photo_name(photo[first + at], name);
    if (st.set.beside) copy(t, name, sizeof t); else put(t, sizeof t, "%s, in DCIM/ROLL%04d", name, r.number);
    d_right(696, BIG_LINE, F_SMALL, WHITE, t);
}

static void key(int k)
{
    if (k == K_BACK || k == K_SET) { big_close(); ui_back(); return; }
    if (!many) return;
    if (k == K_NEXT || k == K_RIGHT || k == K_DOWN) at = (at + 1) % many;
    else if (k == K_PREV || k == K_LEFT || k == K_UP) at = (at + many - 1) % many;
    else return;
    big_ask(photo[first + at]);
}

static void enter(void)
{
    roll r;
    at = many = 0;
    if (!roll_get(prints_of, &r)) return;
    first = photo_after(r.from);
    while (first + many < photos && photo[first + many] <= r.to) many++;
    if (!many || lab_busy()) return;
    big_open(photo[first]);
    lab_do(LAB_VIEW);
}

const screen prints = { enter, draw, key, NULL, NULL };
