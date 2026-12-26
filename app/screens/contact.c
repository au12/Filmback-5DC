/*
 * contact.c - the contact sheet: every frame of a roll, small, on its film.
 *
 * For whoever has switched it on. It opens between Develop and developing,
 * with the button to go on already chosen: who only wants to look presses SET
 * once more. SET on a frame shows it over the whole screen. There it can be
 * left out, or made lighter or darker, and the dial goes to the next one.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { X = 24, Y = 30, STEP_X = 170, STEP_Y = 62 };
static int at;                          /* the frame; -1: the button      */
static int seen;                        /* the step that at is about      */
static int large;                       /* the frame covers the screen    */

static int prints_there(void)
{
    int i, n = 0;
    for (i = 0; i < sheet.count; i++) n += !mark_out(photo[sheet.first + i]);
    return n;
}

/* As with a wax pencil. */
static void cross(int x, int y)
{
    int i, k;
    for (i = 8; i < THUMB_W - 8; i++) for (k = 0; k < 6; k++) {
        int down = i * (THUMB_H - 1) / (THUMB_W - 1);
        d_dot(x + i + k - 3, y + down, RED); d_dot(x + i + k - 3, y + THUMB_H - 1 - down, RED);
    }
}

/* Lighter or darker by: +1 1/3 */
static void by(int ev, char *t, int room)
{
    int a = MAX(ev, -ev), sign = put(t, room, "%s", ev > 0 ? "+" : S_MINUS);
    put(t + sign, room - sign, a % 3 == 0 ? "%d" : a < 3 ? "%d/3" : "%d %d/3", a % 3 == 0 ? a / 3 : a < 3 ? a : a / 3, a % 3);
}

static void draw_large(void)
{
    uint32_t key = photo[sheet.first + at]; int out = mark_out(key), ev = mark_ev(key), x; char t[40];
    big_draw(mark_out(big.of));
    put(t, sizeof t, "%d / %d", at + 1, sheet.count);
    x = MAX(d_text(24, BIG_LINE, F_BODY, WHITE, t) + 24, 130);
    if (out) copy(t, "Left out", sizeof t); else if (ev) by(ev, t, sizeof t); else t[0] = 0;
    d_text(x, BIG_LINE, F_BODY, WHITE, t);
    d_right(696, BIG_LINE, F_SMALL, WHITE, out ? "SET puts it back in" : "Up: lighter. Down: darker. SET: out");
}

static void draw(void)
{
    char t[80]; int i, f, n, pages, last = sheet.step + 1 >= sheet.rolls, ready = sheet.ready == sheet.step + 1;
    if (ready && large) { draw_large(); return; }
    d_clear(BLACK);
    if (!ready) {
        d_text(24, 22, F_HEAD, WHITE, "Contact sheet");
        d_text(24, 120, F_BODY, MIST, sheet.rolls == -2 ? "Not enough memory: switch off and on" : "Getting ready");
        return;
    }
    f = film_find(sheet.file);
    if (f >= 0) d_accent(film[f].accent);
    put(t, sizeof t, "Roll %d", sheet.number);
    i = d_text(24, 22, F_HEAD, WHITE, t);
    d_text(i + 20, 22, F_BODY, MIST, f >= 0 ? film[f].name : sheet.file);
    pages = (sheet.count + SHEET - 1) / SHEET;
    if (pages > 1) { put(t, sizeof t, "Page %d of %d", sheet.page + 1, pages); d_right(696, 22, F_SMALL, GRAY, t); }
    for (i = 0; i < SHEET && sheet.page * SHEET + i < sheet.count; i++) {
        int k = sheet.page * SHEET + i, x = X + i % SHEET_ACROSS * STEP_X, y = Y + i / SHEET_ACROSS * STEP_Y, there = sheet.made_page == sheet.page;
        uint32_t key = photo[sheet.first + k]; int out = mark_out(key), ev = mark_ev(key);
        if (k == at) d_box(x - 4, y - 2, THUMB_W + 8, THUMB_H + 4, ACCENT);
        if (there && big.v && (sheet.made & ~sheet.bad) >> i & 1) d_thumb(big.v->thumbs[i], x, y, out);
        else d_box(x, y, THUMB_W, THUMB_H, COAL);
        if (there && sheet.bad >> i & 1) d_center(x + THUMB_W / 2, y + 28, F_SMALL, GRAY, "No picture");
        if (out) cross(x, y);
        put(t, sizeof t, "%d", k + 1);
        d_text(x, y + THUMB_H + 11, F_SMALL, k == at ? WHITE : AMBER, t);
        if (ev && !out) { by(ev, t, sizeof t); d_right(x + THUMB_W, y + THUMB_H + 11, F_SMALL, k == at ? WHITE : AMBER, t); }
    }
    n = prints_there();
    if (!last) put(t, sizeof t, "Next roll");
    else if (sheet.rolls > 1) put(t, sizeof t, "Develop %d rolls", sheet.rolls);
    else if (!n) put(t, sizeof t, "All are left out");
    else put(t, sizeof t, n == 1 ? "Develop %d frame" : "Develop %d frames", n);
    d_round(406, 216, 290, 22, 5, at < 0 ? ACCENT : COAL);
    d_center(551, 232, F_BODY, at < 0 ? BLACK : MIST, t);
    if (at < 0) {
        put(t, sizeof t, n < sheet.count ? "%d of %d left out" : "The dial goes through the frames", sheet.count - n, sheet.count);
        d_text(24, 232, F_SMALL, GRAY, t);
    } else d_text(24, 232, F_SMALL, WHITE, "SET shows it large");
}

static void turn_to(int k)
{
    at = k;
    if (at < 0 && large) { large = 0; big_close(); }
    if (at >= 0 && at / SHEET != sheet.page) sheet.page = at / SHEET;
    if (large) big_ask(photo[sheet.first + at]);
}

static void go_on(void)
{
    if (sheet.step + 1 < sheet.rolls) { sheet.page = 0; sheet.step++; return; }
    sheet.on = 0;
    ui_only(&home);
    darkroom_start(0);
}

static void key(int k)
{
    uint32_t photo_; int ev, out;
    if (k == K_BACK) {
        marks_save();
        if (large) { large = 0; big_close(); return; }
        sheet.on = 0; ui_back();
        return;
    }
    if (sheet.ready != sheet.step + 1 || !sheet.count) return;
    if (k == K_NEXT || k == K_RIGHT) { marks_save(); turn_to(at + 1 < sheet.count ? at + 1 : -1); return; }
    if (k == K_PREV || k == K_LEFT) { marks_save(); if (at || !large) turn_to(at >= 0 ? at - 1 : sheet.count - 1); return; }
    if (k == K_INFO) { marks_save(); turn_to(-1); return; }     /* straight to the button */
    if (at < 0) {
        if (k == K_SET) go_on();
        else if (k == K_UP) turn_to(sheet.count - 1);
        else if (k == K_DOWN) turn_to(0);
        return;
    }
    photo_ = photo[sheet.first + at]; ev = mark_ev(photo_); out = mark_out(photo_);
    if (k == K_SET && !large) { large = 1; big_open(photo_); }
    else if (k == K_SET) mark_set(photo_, ev, !out);
    else if ((k == K_UP || k == K_DOWN) && !out) {
        mark_set(photo_, ev + (k == K_UP ? 1 : -1), 0);
        if (mark_ev(photo_) == ev) return;
        cli_or(&sheet.again, 1u << at % SHEET);
        if (large) big_ask(photo_);
    }
}

/* The lab has another roll ready, or there was nothing to look at. */
static int round(void)
{
    if (!sheet.on) return 0;
    if (!sheet.rolls) { sheet.on = 0; ui_only(&home); darkroom_start(0); return 1; }
    if (seen != sheet.ready) { seen = sheet.ready; at = -1; large = 0; return 1; }
    return 0;
}

static void enter(void)
{
    static int times;
    at = -1; seen = large = 0; big.on = 0;
    sheet.ready = sheet.step = sheet.page = 0; sheet.rolls = -1; sheet.on = ++times;
    lab_do(LAB_SHEET);
}

/* On the sheet, a picture is there every tenth of a second. */
static int calm(void) { return large ? 0 : 330; }

const screen contact = { enter, draw, key, calm, round };
