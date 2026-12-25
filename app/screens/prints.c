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
static int at, first, many, there;
static uint32_t key_of;

static void fetch(void)
{
    roll r; char path[48];
    there = 0;
    if (!many || lab_busy() || !roll_get(prints_of, &r)) return;
    key_of = photo[first + at];
    proof_path(&r, key_of, path);
    /* where the darkroom's picture usually is */
    there = card_read(path, proof, PROOF_W * PROOF_H * 3 / 2) == PROOF_W * PROOF_H * 3 / 2;
    d_photo_new();
    if (there) d_photo_more(PROOF_H);
}

static void draw(void)
{
    roll r; char t[64]; int x, f;
    d_clear(BLACK);
    if (!roll_get(prints_of, &r)) return;
    f = film_find(r.film);
    if (f >= 0) d_accent(film[f].accent);
    if (lab_busy()) { d_wrap(24, 60, 660, F_BODY, MIST, "The darkroom is busy. Come back when it is done.", 2); return; }
    if (there) d_photo(24, 14);
    else { d_box(24, 14, PHOTO_W, PHOTO_H, COAL); d_center(24 + PHOTO_W / 2, 90, F_BODY, GRAY, many ? "No picture of this one" : "The raws are gone"); }
    put(t, sizeof t, "%d", many ? at + 1 : 0);
    x = d_text(526, 48, F_TITLE, WHITE, t);
    put(t, sizeof t, "/%d", many);
    d_text(x, 48, F_HEAD, GRAY, t);
    put(t, sizeof t, "Roll %d", r.number);
    d_text(526, 70, F_BODY, MIST, t);
    d_text(526, 90, F_SMALL, GRAY, f >= 0 ? film[f].name : r.film);
    if (f >= 0) d_can_small(652, 16, 36, ACCENT, film[f].label);
    if (many) { photo_name(key_of, t); d_text(526, 122, F_SMALL, GRAY, t); }
    /* where in the roll this is */
    if (many) {
        int w = 672 / many, i;
        if (w >= 4) for (i = 0; i < many; i++) d_box(24 + i * 672 / many, 170, w - 2, 8, i == at ? ACCENT : COAL);
        else { d_box(24, 170, 672, 8, COAL); d_box(24 + at * 672 / many, 170, 6, 8, ACCENT); }
    }
    put(t, sizeof t, "DCIM/ROLL%04d", r.number);
    d_text(24, 206, F_BODY, MIST, t);
    d_text(24, 226, F_SMALL, GRAY, "Dial: the next print. The file itself has all 12.7 megapixels.");
}

static void key(int k)
{
    if (k == K_BACK || k == K_SET) { ui_back(); return; }
    if (!many) return;
    if (k == K_NEXT || k == K_RIGHT || k == K_DOWN) at = (at + 1) % many;
    else if (k == K_PREV || k == K_LEFT || k == K_UP) at = (at + many - 1) % many;
    else return;
    fetch();
}

static void enter(void)
{
    roll r;
    at = many = 0;
    if (!roll_get(prints_of, &r)) return;
    first = photo_after(r.from);
    while (first + many < photos && photo[first + many] <= r.to) many++;
    fetch();
}

const screen prints = { enter, draw, key, NULL, NULL };
