/*
 * home.c - the first thing you see: which film is loaded, how far it has
 * got, and what you can do now.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { DEVELOP, FILM, ROLLS_, SETUP, CAMERA, ITEMS };
static int at = -1;

enum { X = 224 };                       /* right of the cartridge         */

/* The cartridge, and its film with a light for every frame taken. */
static void strip(int y, const roll *r, const film_card *f)
{
    enum { TALL = 40, END = 700 };
    static const film_card none = { .accent = { 70, 72, 78 }, .accent2 = { 110, 112, 118 }, .label = 0 };
    int from = 20, base, n, i, gap, wide, shown, taken;
    can_begin(f);
    from = d_can(20, 12, 150, f ? f : &none, 0, 0);
    base = f ? can_base(f->kind) : COAL;
    d_box(from, y, END - from, TALL, base);
    for (i = from + 10; i < END - 8; i += 18) { d_box(i, y + 3, 8, 3, BLACK); d_box(i, y + TALL - 6, 8, 3, BLACK); }
    from = MAX(from, X - 6);
    n = r && r->length ? r->length : 24;
    taken = r ? r->frames : 0;
    shown = r && !r->length && taken > n ? n : taken;
    wide = (END - from - 10) * 16 / n; gap = n > 36 ? 2 : n > 24 ? 4 : 6;
    for (i = 0; i < n; i++) {
        int x = from + 6 + (i * wide >> 4), w = (wide >> 4) - gap;
        if (i < shown) d_box(x, y + 9, w, TALL - 18, ACCENT);
        else if (r && (r->length || i == shown)) d_box(x, y + 9, w, TALL - 18, SLATE);
        else d_box(x, y + 9, w, TALL - 18, r ? COAL : BLACK);
    }
}

static void dock(int y)
{
    static const struct { const char *name; int icon; } item[ITEMS] = {
        {"Develop", I_DEVELOP}, {"Film", I_FILM}, {"Prints", I_ROLLS}, {"Settings", I_SETTINGS}, {"Camera", I_CAMERA} };
    int i, w = 134;
    for (i = 0; i < ITEMS; i++) {
        int x = 24 + i * w + 2, on = i == at, dim = i == DEVELOP && !lab_waiting() && !lab_busy();
        if (on) d_round(x, y, w - 4, 45, 7, ACCENT);
        d_icon(x + (w - 4 - ICON_W) / 2, y + 4, item[i].icon, on ? BLACK : dim ? SLATE : MIST);
        d_center(x + (w - 4) / 2, y + 40, F_SMALL, on ? BLACK : dim ? SLATE : GRAY, item[i].name);
    }
}

static const char asleep[] = "Fell asleep? Try Stay awake.";

static void draw(void)
{
    roll r; char t[80]; int have = roll_get(0, &r), i = have ? film_find(r.film) : -1, x, waiting = rolls_that_are(ROLL_WAITING);
    uint32_t from; int loose = photos_loose(&from), ready = lab_waiting(), cut = st.set.at_work && waiting && !lab_busy();
    if (have && new_photos) { r.frames = (uint16_t)(r.frames + new_photos); ready += new_photos; }
    if (at < 0) at = ready ? DEVELOP : FILM;

    d_clear(BLACK);
    strip(80, have ? &r : NULL, i >= 0 ? &film[i] : NULL);
    if (have) {
        put(t, sizeof t, i >= 0 && film[i].maker[0] ? "ROLL %d  " S_DOT "  %s" : "ROLL %d", r.number, i >= 0 ? film[i].maker : "");
        d_text(X, 22, F_SMALL, GRAY, t);
        if (r.push) { push_text(r.push, t, sizeof t); d_right(696, 22, F_SMALL, GRAY, t); }
        d_name(X, 50, 692 - X, i >= 0 ? film[i].name : r.film);
        if (i >= 0) d_text(X, 69, F_SMALL, MIST, film[i].desc);
    } else {
        d_text(X, 22, F_SMALL, GRAY, "FILMBACK");
        d_text(X, 50, F_TITLE, WHITE, "No film loaded");
        d_text(X, 69, F_SMALL, MIST, "Choose a film, shoot raw, develop the roll.");
    }

    if (have) {
        int left = r.length - r.frames;
        put(t, sizeof t, "%d", r.frames);
        x = d_text(X - 2, 164, F_BIG, WHITE, t) + 8;
        if (r.length) { put(t, sizeof t, "/%d", r.length); x = d_text(x, 164, F_TITLE, GRAY, t); }
        x = MAX(x + 22, X + 170);
        if (r.length && left > 0) put(t, sizeof t, left == 1 ? "1 frame left" : "%d frames left", left);
        else if (r.length) put(t, sizeof t, "Roll full, ready to develop");
        else put(t, sizeof t, r.frames == 1 ? "frame taken" : "frames taken");
        d_text(x, 145, F_BODY, WHITE, t);
        if (cut) d_text(x, 163, F_SMALL, AMBER, asleep);
        else if (jpeg_only) { d_text(x, 163, F_SMALL, AMBER, "JPEG only. Shoot raw."); }
        else if (waiting) { put(t, sizeof t, waiting == 1 ? "1 more roll, %d frames" : "%d more rolls, %d frames", waiting == 1 ? ready - r.frames : waiting, ready - r.frames); d_text(x, 163, F_SMALL, MIST, t); }
    } else if (ready) {
        put(t, sizeof t, "%d", ready);
        x = d_text(X - 2, 164, F_BIG, WHITE, t);
        d_text(MAX(x + 22, X + 90), 145, F_BODY, WHITE, ready == 1 ? "frame to develop" : "frames to develop");
        if (cut) d_text(MAX(x + 22, X + 90), 163, F_SMALL, AMBER, asleep);
    } else if (loose) {
        put(t, sizeof t, "%d", loose);
        x = d_text(X - 2, 164, F_BIG, WHITE, t);
        d_text(MAX(x + 22, X + 90), 145, F_BODY, WHITE, loose == 1 ? "raw is on no roll yet" : "raws are on no roll yet");
        d_text(MAX(x + 22, X + 90), 163, F_SMALL, MIST, loose == 1 ? "Load a film to put it on one." : "Load a film to put them on one.");
    }
    dock(191);
}

static void key(int k)
{
    if (k == K_PREV || k == K_LEFT) at = (at + ITEMS - 1) % ITEMS;
    else if (k == K_NEXT || k == K_RIGHT) at = (at + 1) % ITEMS;
    else if (k == K_BACK) ui_canon_menu();
    else if (k == K_INFO) ui_go(&help);
    else if (k == K_SET) switch (at) {
        case DEVELOP: if (lab_busy()) ui_go(&darkroom); else if (lab_waiting() || new_photos) darkroom_go(); break;
        case FILM:    { roll r; shelf_for = roll_get(0, &r) ? r.number : 0; ui_go(&shelf); break; }
        case ROLLS_:  ui_go(&rolls_list); break;
        case SETUP:   ui_go(&setup); break;
        case CAMERA:  ui_canon_menu(); break;
    }
}

static void enter(void)
{
    static int opened;
    if (opened != ui_opened) { opened = ui_opened; at = -1; }   /* start with what makes sense now */
    if (new_photos && !lab_busy()) lab_do(LAB_LOOK);
}

const screen home = { enter, draw, key, NULL, NULL };
