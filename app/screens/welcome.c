/*
 * welcome.c - once, on the first start.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

static void draw(void)
{
    d_clear(BLACK);
    d_text(24, 50, F_TITLE, WHITE, "Your 5D shoots film now.");
    d_wrap(24, 84, 660, F_BODY, MIST,
           "Load a film, take photos in raw, and develop the whole roll here when you are done.\n"
           "Nothing in the camera has been replaced. Without this card it is the 5D it always was.", 5);
    d_round(24, 192, 672, 38, 7, ACCENT);
    d_center(360, 218, F_HEAD, BLACK, "Choose the first film");
}

static void key(int k)
{
    st.set.seen = 1; state_save();
    if (k == K_SET) { shelf_for = 0; ui_only(&home); ui_go(&shelf); }
    else ui_only(&home);
}

const screen welcome = { NULL, draw, key, NULL, NULL };
