/*
 * load.c - a new roll: how many frames, pushed or pulled, from which photo.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { LOAD, LENGTH, PUSH, FROM, ITEMS };
enum { X = 280 };                       /* right of the cartridge and its film */
static int at, older, loose, out;
static uint32_t loose_from;

static const uint8_t lengths[] = { 12, 24, 36, 72, 0 };

void push_text(int p, char *t, int room)
{
    int a = p < 0 ? -p : p; const char *sign = p > 0 ? "+" : S_MINUS;
    if (!p) put(t, room, "As rated");
    else if (a < 3) put(t, room, "%s%d/3 stop", sign, a);
    else if (a % 3) put(t, room, "%s%d %d/3 stops", sign, a / 3, a % 3);
    else put(t, room, "%s%d stop%s", sign, a / 3, a > 3 ? "s" : "");
}

static void value(char *t, int room, int item)
{
    if (item == LENGTH) { if (st.set.length) put(t, room, "%d frames", st.set.length); else put(t, room, "No limit"); }
    else if (item == PUSH) push_text(st.set.push, t, room);
    else if (older) put(t, room, "%d already here", loose);
    else put(t, room, "The next photo");
}

static void draw(void)
{
    static const char *const name[ITEMS] = { "", "Length", "Push or pull", "Starts with" };
    static const char *const about[ITEMS] = {
        "", "When it is full, the next roll of the same film begins by itself.",
        "Brighter or darker prints for the whole roll.",
        "Raws that are on the card but on no roll can go on this one." };
    int i, f = film_find(st.set.film); char t[40];
    d_clear(BLACK);
    if (f >= 0) { can_begin(&film[f]); d_can(20, 12, 150, &film[f], 0, out); };
    if (out < 60) { out += 12; ui_soon(); }
    d_text(X, 22, F_SMALL, GRAY, "NEW ROLL");
    d_name(X, 50, 692 - X, f >= 0 ? film[f].name : st.set.film);
    for (i = LENGTH; i < ITEMS; i++) {
        int y = 68 + (i - 1) * 30, on = i == at;
        if (i == FROM && !loose) continue;
        if (on) d_round(X - 14, y, 708 - X + 14, 28, 5, COAL);
        if (on) d_box(X - 14, y + 5, 5, 18, ACCENT);
        d_text(X, y + 20, F_BODY, on ? WHITE : MIST, name[i]);
        value(t, sizeof t, i);
        d_right(692, y + 20, F_BODY, on ? ACCENT : MIST, t);
    }
    d_text(28, 178, F_SMALL, GRAY, about[at]);
    d_round(24, 192, 672, 38, 7, at == LOAD ? ACCENT : COAL);
    d_center(360, 218, F_HEAD, at == LOAD ? BLACK : MIST, "Load film");
}

static void change(int by)
{
    int i;
    if (at == LENGTH) {
        for (i = 0; i < COUNT(lengths) - 1 && lengths[i] != st.set.length; i++) { }
        st.set.length = lengths[(i + by + COUNT(lengths)) % COUNT(lengths)];
    } else if (at == PUSH) { i = st.set.push + by; st.set.push = (int8_t)(i > 6 ? -6 : i < -6 ? 6 : i); }
    else if (at == FROM) older = !older;
}

static void load(void)
{
    roll r;
    memset(&r, 0, sizeof r);
    r.is = ROLL_LOADED; r.length = st.set.length; r.push = st.set.push;
    copy(r.film, st.set.film, FILE_NAME);
    r.from = older ? loose_from : photos ? photo[photos - 1] : 0;
    r.frames = (uint16_t)(older ? loose : 0);
    if (!roll_add(&r)) { note("too many rolls wait"); return; }
    note("roll %d: %s, %d frames, push %d, after %d", r.number, r.film, r.length, r.push, (int)r.from);
    state_save();
    if (older) lab_do(LAB_LOOK);        /* it may be more than one roll */
    ui_only(&home);
}

static int step(int from, int by)
{
    do from = (from + by + ITEMS) % ITEMS; while (from == FROM && !loose);
    return from;
}

static void key(int k)
{
    if (k == K_PREV || k == K_UP) at = step(at, -1);
    else if (k == K_NEXT || k == K_DOWN) at = step(at, 1);
    else if (k == K_BACK) ui_back();
    else if (k == K_LEFT) { if (at == LOAD) ui_back(); else change(-1); }
    else if (k == K_RIGHT) change(1);
    else if (k == K_SET) { if (at == LOAD) load(); else change(1); }
}

static void enter(void) { at = LOAD; out = 0; older = 0; loose = photos_loose(&loose_from); }

const screen load_film = { enter, draw, key, NULL, NULL };
