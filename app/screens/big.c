/*
 * big.c - a photo over the whole screen, with one line below it.
 *
 * For the prints and for the contact sheet. The photo takes the lab about half
 * a second; until then the one before stays, and the line below it is already
 * about the new one. Buttons are answered all the time.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

static int on_page;                     /* there is a photo on the page   */

void big_ask(uint32_t key)
{
    big.key = key; big.wish++;
    lab_wake();
}

void big_open(uint32_t key)
{
    static int times;
    on_page = 0;
    big.failed = 0; big.on = ++times;
    big_ask(key);
}

void big_close(void)
{
    big.on = 0;
    if (big.full) { d_clear(BLACK); d_show(0); }        /* not through to what Canon has below */
    layer_back();
    lab_wake();
}

/* The lab waits while this runs: what is there stays as it is. */
void big_draw(int faint)
{
    if (big.made && big.v && !big.none && big.full && !layer_show()) { big.made = 0; big_ask(big.key); }    /* again, in 16 colors */
    if (big.made && big.v && !big.none) {
        if (big.full) d_glass(faint); else d_view(big.v, faint);
        on_page = 1; big.shown = big.made;
    }
    else if (big.made || big.failed || !on_page) {
        d_clear(BLACK);
        on_page = 0; big.shown = big.made;
        if (big.made || big.failed) d_center(W / 2, VIEW_ROWS / 2, F_BODY, WHITE, big.failed ? "Not enough memory: switch off and on" : "No picture of this one");
    }
    d_box(0, VIEW_ROWS, W, H - VIEW_ROWS, BLACK);
}
