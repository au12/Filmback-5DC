/*
 * full.c - a roll is full. Comes up by itself after its last frame, and stays
 * until a button is pressed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

static roll r;
static int turn;

static void enter(void)
{
    turn = 256;
    /* the card has been looked through by now, or is about to be */
    if (!roll_get(0, &r)) r.number = 0;
}

static void draw(void)
{
    char t[80]; int i = r.number ? film_find(r.film) : -1;
    d_clear(BLACK);
    if (i >= 0) d_can(20, 12, 150, &film[i], 0, turn, turn / 2);
    if (turn) { turn = turn > 16 ? turn * 3 / 5 : 0; ui_soon(); }       /* it is wound back */
    put(t, sizeof t, "ROLL %d", r.number);
    d_text(236, 22, F_SMALL, GRAY, t);
    d_text(236, 58, F_TITLE, WHITE, "The roll is full");
    put(t, sizeof t, "%d frames on %s", r.length, i >= 0 ? film[i].name : r.film);
    d_text(236, 84, F_BODY, MIST, t);
    d_round(236, 110, 460, 38, 7, ACCENT);
    d_center(466, 136, F_HEAD, BLACK, "SET develops it now");
    d_text(24, 200, F_BODY, WHITE, "Or just go on shooting.");
    d_text(24, 222, F_SMALL, GRAY, "The next roll of the same film is in the camera already.");
}

static void key(int k)
{
    st.set.full_seen[0] = (uint8_t)r.number; st.set.full_seen[1] = (uint8_t)(r.number >> 8);
    state_save();
    if (k == K_SET) darkroom_go(); else ui_leave();
}

const screen full = { enter, draw, key, NULL };
