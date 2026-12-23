/*
 * home.c - the first thing you see: which film is loaded, how far it has
 * got, and what you can do now.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { DEVELOP, FILM, ROLLS_, SETUP, CAMERA, ITEMS };
static int at = -1;

/* The cartridge with its strip of film; a light for every frame taken. */
static void strip(int y, const roll *r)
{
    enum { X = 24, CAN = 74, H_ = 44, END = 696 };
    int from = X + CAN, n, i, gap, wide, shown, taken;
    int color = r ? ACCENT : SLATE;
    /* film */
    d_box(from - 6, y + 5, END - from + 6, H_ - 10, COAL);
    for (i = from + 8; i < END - 8; i += 18) { d_box(i, y + 8, 8, 3, BLACK); d_box(i, y + H_ - 11, 8, 3, BLACK); }
    n = r && r->length ? r->length : 24;
    taken = r ? r->frames : 0;
    shown = r && !r->length && taken > n ? n : taken;
    wide = (END - from - 12) * 16 / n; gap = n > 24 ? 4 : 6;
    for (i = 0; i < n; i++) {
        int x = from + 6 + (i * wide >> 4), w = (wide >> 4) - gap;
        if (i < shown) d_box(x, y + 14, w, H_ - 28, ACCENT);
        else if (r && (r->length || i == shown)) d_box(x, y + 14, w, H_ - 28, SLATE);
        else d_box(x, y + 14, w, H_ - 28, r ? COAL : BLACK);
    }
    /* cartridge */
    d_round(X + 20, y - 4, 34, 8, 2, MIST);
    d_round(X, y, CAN, H_, 3, MIST);
    d_box(X, y + 5, CAN, H_ - 10, color);
    d_box(X, y + 5, CAN, 2, SLATE); d_box(X, y + H_ - 7, CAN, 2, SLATE);
    d_box(X + 10, y + 7, 6, H_ - 14, r ? WHITE : GRAY);
    d_box(X + CAN - 6, y + 3, 10, H_ - 6, SLATE);
    if (r && r->length) { char t[8]; put(t, sizeof t, "%d", r->length); d_center(X + 42, y + 29, F_HEAD, BLACK, t); }
}

static void dock(int y)
{
    static const struct { const char *name; int icon; } item[ITEMS] = {
        {"Develop", I_DEVELOP}, {"Film", I_FILM}, {"Rolls", I_ROLLS}, {"Settings", I_SETTINGS}, {"Camera", I_CAMERA} };
    int i, w = 134;
    for (i = 0; i < ITEMS; i++) {
        int x = 24 + i * w + 2, on = i == at, dim = i == DEVELOP && !lab_waiting() && !lab_busy();
        if (on) d_round(x, y, w - 4, 45, 7, ACCENT);
        d_icon(x + (w - 4 - ICON_W) / 2, y + 4, item[i].icon, on ? BLACK : dim ? SLATE : MIST);
        d_center(x + (w - 4) / 2, y + 40, F_SMALL, on ? BLACK : dim ? SLATE : GRAY, item[i].name);
    }
}

static const char asleep[] = "Fell asleep? Set Auto power off to Off.";

static void draw(void)
{
    roll r; char t[80]; int have = roll_get(0, &r), i = have ? film_find(r.film) : -1, x, waiting = rolls_that_are(ROLL_WAITING);
    uint32_t from; int loose = photos_loose(&from), ready = lab_waiting(), cut = st.set.at_work && waiting && !lab_busy();
    if (have && new_photos) { r.frames = (uint16_t)(r.frames + new_photos); ready += new_photos; }
    if (i >= 0) d_accent(film[i].accent);
    if (at < 0) at = ready ? DEVELOP : FILM;

    d_clear(BLACK);
    if (have) {
        put(t, sizeof t, "ROLL %d", r.number);
        d_text(24, 22, F_SMALL, GRAY, t);
        if (r.push) { push_text(r.push, t, sizeof t); d_right(696, 22, F_SMALL, GRAY, t); }
        d_text(24, 52, F_TITLE, WHITE, i >= 0 ? film[i].name : r.film);
        if (i >= 0) d_text(24, 70, F_SMALL, MIST, film[i].desc);
    } else {
        d_text(24, 22, F_SMALL, GRAY, "FILMBACK");
        d_text(24, 52, F_TITLE, WHITE, "No film loaded");
        d_text(24, 70, F_SMALL, MIST, "Choose a film, shoot raw, develop the roll when it is full.");
    }
    strip(83, have ? &r : NULL);

    if (have) {
        int left = r.length - r.frames;
        put(t, sizeof t, "%d", r.frames);
        x = d_text(22, 178, F_BIG, WHITE, t) + 8;
        if (r.length) { put(t, sizeof t, "/%d", r.length); x = d_text(x, 178, F_TITLE, GRAY, t); }
        x = MAX(x + 26, 210);
        if (r.length && left > 0) put(t, sizeof t, left == 1 ? "1 frame left" : "%d frames left", left);
        else if (r.length) put(t, sizeof t, "Roll full, ready to develop");
        else put(t, sizeof t, r.frames == 1 ? "frame taken" : "frames taken");
        d_text(x, 157, F_BODY, WHITE, t);
        if (cut) d_text(x, 176, F_SMALL, AMBER, asleep);
        else if (jpeg_only) { d_text(x, 176, F_SMALL, AMBER, "JPEG only. Set Quality to RAW."); }
        else if (waiting) { put(t, sizeof t, waiting == 1 ? "1 more roll waits, %d frames" : "%d more rolls wait, %d frames", waiting == 1 ? ready - r.frames : waiting, ready - r.frames); d_text(x, 176, F_SMALL, MIST, t); }
    } else if (ready) {
        put(t, sizeof t, "%d", ready);
        x = d_text(22, 178, F_BIG, WHITE, t);
        d_text(MAX(x + 26, 130), 157, F_BODY, WHITE, ready == 1 ? "frame waits to be developed" : "frames wait to be developed");
        if (cut) d_text(MAX(x + 26, 130), 176, F_SMALL, AMBER, asleep);
    } else if (loose) {
        put(t, sizeof t, "%d", loose);
        x = d_text(22, 178, F_BIG, WHITE, t);
        d_text(MAX(x + 26, 130), 157, F_BODY, WHITE, loose == 1 ? "raw on the card is on no roll" : "raws on the card are on no roll");
        d_text(MAX(x + 26, 130), 176, F_SMALL, MIST, loose == 1 ? "Load a film to put it on one." : "Load a film to put them on one.");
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
        case DEVELOP: if (lab_busy()) ui_go(&darkroom); else if (lab_waiting() || new_photos) { lab_do(LAB_DEVELOP); ui_go(&darkroom); } break;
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

const screen home = { enter, draw, key, NULL };
