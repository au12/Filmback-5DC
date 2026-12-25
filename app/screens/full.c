/*
 * full.c - a roll is full. Comes up by itself after its last frame, and stays
 * until a button is pressed. If nobody does, the camera has been put down, and
 * the roll is developed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

enum { WAITS = 20 };                    /* seconds                        */
static roll r;
static int turn, left;                  /* left: seconds to go, 0: it waits for a button */
static uint32_t since;

static void enter(void)
{
    turn = 256;
    /* the card has been looked through by now, or is about to be */
    if (!roll_get(0, &r)) r.number = 0;
    left = ui_alone && lab_by_itself() ? WAITS : 0;
    since = now();
}

static void draw(void)
{
    char t[80]; int i = r.number ? film_find(r.film) : -1;
    d_clear(BLACK);
    if (i >= 0) { can_begin(&film[i]); d_can(20, 12, 150, &film[i], turn, turn / 2); }
    if (turn) { turn = turn > 16 ? turn * 3 / 5 : 0; ui_soon(); }       /* it is wound back */
    put(t, sizeof t, "ROLL %d", r.number);
    d_text(236, 22, F_SMALL, GRAY, t);
    d_text(236, 58, F_TITLE, WHITE, "The roll is full");
    put(t, sizeof t, "%d frames on %s", r.length, i >= 0 ? film[i].name : r.film);
    d_text(236, 84, F_BODY, MIST, t);
    d_round(236, 110, 460, 38, 7, ACCENT);
    if (left) {
        put(t, sizeof t, "Develops in %d s", left);
        d_center(466, 136, F_HEAD, BLACK, t);
        d_text(24, 200, F_BODY, WHITE, "SET starts at once. Any other button: not now.");
    } else {
        d_center(466, 136, F_HEAD, BLACK, st.set.sheet ? "SET shows its contact sheet" : "SET develops it now");
        d_text(24, 200, F_BODY, WHITE, "Or just go on shooting.");
    }
    d_text(24, 222, F_SMALL, GRAY, "The next roll of the same film is in the camera already.");
}

static void told(void)
{
    st.set.full_seen[0] = (uint8_t)r.number; st.set.full_seen[1] = (uint8_t)(r.number >> 8);
    state_save();
}

static void key(int k)
{
    int alone = left;
    left = 0;
    told();
    if (k != K_SET) ui_leave(); else if (alone) darkroom_start(1); else darkroom_go();
}

/* The countdown. */
static int round(void)
{
    int is;
    if (!left) return 0;
    is = WAITS - (int)((now() - since) / 1000);
    if (is == left) return 0;
    left = MAX(is, 0);
    if (!left) { note("roll %d: nobody said no", r.number); told(); darkroom_start(1); }
    return 1;
}

const screen full = { enter, draw, key, NULL, round };
