/*
 * rolls.c - every roll: loaded, waiting, developed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "list.h"

static list l;
static int chosen;                      /* its number; 0: none, the list is shown */
static int act, sure;

static int count(void) { int n = 0; while (n < ROLLS && st.r[n].number) n++; return n; }

enum { BACK, DEVELOP, CHANGE, UNLOAD, LOOK, AGAIN, DELETE };

static int actions(const roll *r, uint8_t *what)
{
    int n = 0;
    if (r->is == ROLL_WAITING) { what[n++] = DEVELOP; what[n++] = CHANGE; }
    if (r->is == ROLL_LOADED) { what[n++] = CHANGE; what[n++] = UNLOAD; }
    if (r->is == ROLL_DONE) {
        if (r->prints) what[n++] = LOOK;
        what[n++] = AGAIN;
        if (r->prints && !st.set.beside) what[n++] = DELETE;
    }
    if (n < 3) what[n++] = BACK;
    return n;
}

static void draw(void)
{
    static const uint8_t cans[6] = { BROWN, SKIN, SKY, NAVY, EMBER, MOSS };
    char a[48], b[48]; int i, n = count();
    if (chosen) {
        static const char *const name[] = { "Back", "Develop all that wait", "Change its film", "Take it out",
                                            "Look at the prints", "Print it again on another film", "Delete its prints" };
        roll r; uint8_t what[4]; int f;
        if (!roll_get(chosen, &r)) { chosen = 0; return; }
        f = film_find(r.film);
        put(a, sizeof a, "Roll %d", r.number);
        list_title(a, r.is == ROLL_DONE ? "Developed" : r.is == ROLL_WAITING ? "Waits to be developed" : "In the camera");
        if (f >= 0) { can_begin(&film[f]); d_can(596, 30, 72, &film[f], 0, 0); };
        d_text(24, 66, F_TITLE, WHITE, f >= 0 ? film[f].name : r.film);
        put(a, sizeof a, r.frames == 1 ? "%d frame" : "%d frames", r.frames);
        if (r.is == ROLL_DONE) put(a, sizeof a, "%d frames, %d prints, %d min", r.frames, r.prints, (int)(r.seconds + 30) / 60);
        d_text(24, 88, F_BODY, MIST, a);
        n = actions(&r, what);
        for (i = 0; i < n; i++) {
            int y = 106 + i * 32, ask = what[i] == DELETE && sure;
            d_round(24, y, 672, 29, 6, ask ? RED : i == act ? ACCENT : COAL);
            d_text(44, y + 20, F_BODY, ask ? WHITE : i == act ? BLACK : MIST, ask ? "Really delete them? SET again: yes" : name[what[i]]);
        }
        if (sure) d_text(24, 226, F_SMALL, GRAY, "The raws stay in any case. Any other button keeps the prints.");
        return;
    }
    put(a, sizeof a, "%d raws on this card", photos);
    list_title("Prints", a);
    list_scroll(&l, n);
    if (!n) d_wrap(24, 76, 660, F_BODY, MIST, "No rolls yet. Load a film and take some photos in raw.", 3);
    for (i = 0; i < n; i++) {
        const roll *r = &st.r[i]; int f = film_find(r->film);
        if (r->is == ROLL_DONE) put(b, sizeof b, "%d prints", r->prints);
        else if (r->is == ROLL_WAITING) put(b, sizeof b, "%d to develop", MAX(r->frames - r->prints - r->failed, 0));
        else if (r->length) put(b, sizeof b, "%d of %d", r->frames, r->length);
        else put(b, sizeof b, "%d frames", r->frames);
        if (!list_row(&l, i, "", b, r->is == ROLL_DONE ? GRAY : r->is == ROLL_WAITING ? AMBER : GREEN)) continue;
        put(a, sizeof a, "%d", r->number);
        if (f >= 0) { d_color(cans[(i - l.top) % 6], film[f].accent); d_can_small(84, LIST_Y + (i - l.top) * LIST_STEP + 3, 19, cans[(i - l.top) % 6], film[f].label); }
        d_right(74, LIST_Y + (i - l.top) * LIST_STEP + 18, F_BODY, GRAY, a);
        d_text(120, LIST_Y + (i - l.top) * LIST_STEP + 18, F_BODY, i == l.at ? WHITE : MIST, f >= 0 ? film[f].name : r->film);
    }
    d_text(24, 226, F_SMALL, GRAY, "SET shows what you can do with a roll.");
}

static void do_it(void)
{
    uint8_t what[4]; roll r; int n;
    if (!roll_get(chosen, &r)) { chosen = 0; return; }
    n = actions(&r, what);
    switch (act < n ? what[act] : BACK) {
    case DEVELOP: chosen = 0; darkroom_go(); break;
    case LOOK:    prints_of = r.number; ui_go(&prints); break;
    case DELETE:
        if (!sure) { sure = 1; return; }
        lab_roll = r.number; chosen = 0; lab_do(LAB_DELETE);
        break;
    case UNLOAD:
        /* an empty roll disappears, one with photos waits to be developed */
        if (r.frames) { r.is = ROLL_WAITING; r.to = photos ? photo[photos - 1] : r.from; }
        else { r.is = ROLL_DONE; r.to = r.from; }
        roll_put(&r); state_save(); chosen = 0;
        break;
    case AGAIN:                         /* a second roll of the same photos */
        r.is = ROLL_WAITING; r.done = 0; r.prints = r.failed = 0; r.seconds = 0;
        if (!roll_add(&r)) { chosen = 0; return; }
        state_save();
        /* fall through */
    case CHANGE:
        shelf_for = r.number; chosen = 0;
        ui_go(&shelf);
        break;
    default: chosen = 0;
    }
}

static void key(int k)
{
    if (chosen) {
        uint8_t what[4]; roll r; int n = roll_get(chosen, &r) ? actions(&r, what) : 1;
        if (sure && k != K_SET) { sure = 0; return; }
        if (k == K_PREV || k == K_UP) act = (act + n - 1) % n;
        else if (k == K_NEXT || k == K_DOWN) act = (act + 1) % n;
        else if (k == K_BACK || k == K_LEFT) chosen = 0;
        else if (k == K_SET) do_it();
        return;
    }
    if (list_key(&l, k, count())) return;
    if (k == K_BACK || k == K_LEFT) ui_back();
    else if ((k == K_SET || k == K_RIGHT) && count()) { chosen = st.r[l.at].number; act = sure = 0; }
}

static void enter(void) { sure = 0; }

const screen rolls_list = { enter, draw, key, NULL, NULL };
