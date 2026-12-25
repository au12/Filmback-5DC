/*
 * darkroom.c - watching a roll being developed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app.h"

static int shown;                       /* which print the picture is of  */
static int asking;
static int first;                       /* a word before it starts          */

static void left(char *t, int room)
{
    int ms = lab.ms ? lab.ms : 17000, s;
    int whole = lab.total - lab.total_done, done = lab.rows ? lab.row * 100 / lab.rows : 0;
    s = (int)(((long)whole * 100 - done) * (ms / 100) / 1000);
    if (s > 90) put(t, room, "%s%d min left", lab.ms ? "" : "about ", (s + 30) / 60);
    else put(t, room, "%d s left", MAX(s, 1));
}

static void draw(void)
{
    char t[80]; int busy = lab_busy(), all, x;
    d_clear(BLACK);
    d_accent(lab.accent);
    if (first && !busy) {
        int n = lab_waiting() + new_photos;
        put(t, sizeof t, "Develop %d frames", n);
        d_text(24, 52, F_TITLE, WHITE, t);
        put(t, sizeof t, "About %d min. Will the camera stay on?", MAX((n * 19 + 30) / 60, 1));
        d_text(24, 84, F_BODY, WHITE, t);
        d_wrap(24, 114, 672, F_BODY, st.set.at_work ? AMBER : MIST, st.set.at_work ?
               "Last time it switched itself off. Try Stay awake, in the settings, or Auto power off in Canon" S_QUOTE "s menu." :
               "It may switch itself off. Try Stay awake, in the settings, or Auto power off in Canon" S_QUOTE "s menu.", 2);
        d_text(24, 200, F_BODY, WHITE, "SET develops. MENU opens Canon" S_QUOTE "s menu.");
        d_text(24, 222, F_SMALL, GRAY, "If it switches off, nothing is lost: Develop goes on later.");
        return;
    }
    if (busy || lab.prints) {
        /* the paper lies under the safelight until the picture is there */
        d_box(24, 14, PHOTO_W, PHOTO_H, EMBER);
        if (shown != lab.picture) { shown = lab.picture; d_photo_new(); }
        d_photo_more(proof_rows);
        d_photo(24, 14);
    }
    if (busy) {
        put(t, sizeof t, "%d", lab.frame ? lab.frame : 1);
        x = d_text(526, 48, F_TITLE, WHITE, t);
        put(t, sizeof t, "/%d", lab.frames);
        d_text(x, 48, F_HEAD, GRAY, t);
        put(t, sizeof t, "Roll %d", lab.roll);
        d_text(526, 70, F_BODY, MIST, t);
        d_text(526, 90, F_SMALL, GRAY, lab.film);
        d_can_small(652, 16, 36, ACCENT, lab.label);
        d_text(526, 122, F_SMALL, GRAY, lab.name);
        d_wrap(526, 138, 186, F_SMALL, GRAY, lab.exposure, 2);
        /* the whole job */
        all = lab.total ? (lab.total_done * 100 + (lab.rows ? lab.row * 100 / lab.rows : 0)) * 672 / (lab.total * 100) : 0;
        d_box(24, 170, 672, 6, COAL);
        d_box(24, 170, MIN(all, 672), 6, RED);
        if (asking) {
            d_text(24, 204, F_BODY, WHITE, "Stop developing? Finished prints stay.");
            d_text(24, 226, F_SMALL, MIST, "SET stops. Any other button goes on.");
        } else {
            left(t, sizeof t);
            if (!lab.total) put(t, sizeof t, "Getting ready");
            d_text(24, 200, F_BODY, WHITE, t);
            d_text(24, 222, F_SMALL, GRAY, "You can take photos at any time: this waits. SET stops it.");
        }
        return;
    }
    /* finished */
    if (lab.prints) {
        put(t, sizeof t, "%d", lab.prints);
        x = d_text(526, 48, F_TITLE, WHITE, t);
        d_text(x + 10, 48, F_HEAD, GRAY, lab.prints == 1 ? "print" : "prints");
        put(t, sizeof t, "Roll %d", lab.roll);
        d_text(526, 70, F_BODY, MIST, t);
        d_text(526, 90, F_SMALL, GRAY, lab.film);
    }
    if (lab.prints) d_can_small(526, 104, 48, ACCENT, lab.label);
    if (lab.failed) { put(t, sizeof t, "%d with a fault", lab.failed); d_text(526, 122, F_SMALL, AMBER, t); }
    if (lab.text[0]) d_wrap(24, 190, 672, F_BODY, AMBER, lab.text, 2);
    else if (lab.ended == FB_E_WRITE) d_wrap(24, 190, 672, F_BODY, AMBER, "The card is full or can" S_QUOTE "t be written. Make room, then develop again: it goes on where it stopped.", 2);
    else if (lab.ended == FB_E_MEMORY) d_wrap(24, 190, 672, F_BODY, AMBER, "Not enough memory just now. Switch the camera off and on, then develop again.", 2);
    else if (lab.ended == FB_STOPPED) d_wrap(24, 190, 672, F_BODY, WHITE, "Stopped. Develop goes on where it left off.", 2);
    else if (!lab.prints) d_text(24, 190, F_BODY, WHITE, "Nothing to develop.");
    else {
        if (st.set.beside) put(t, sizeof t, "The prints are beside your raws.");
        else put(t, sizeof t, "In the folder DCIM/ROLL%04d", lab.roll);
        d_text(24, 190, F_BODY, WHITE, t);
    }
    d_text(24, 226, F_SMALL, GRAY, "SET or MENU goes back.");
}

static void key(int k)
{
    if (first && !lab_busy()) {
        if (k == K_SET) { first = 0; lab_do(LAB_DEVELOP); }
        else if (k == K_BACK) { first = 0; ui_canon_menu(); }
        else if (k == K_LEFT) { first = 0; ui_back(); }
        return;
    }
    if (lab_busy()) {
        if (asking) { if (k == K_SET) lab.stop = 1; asking = 0; }
        else if (k == K_SET) asking = 1;
        else if (k == K_BACK) ui_back();
    } else if (k == K_SET || k == K_BACK) ui_only(&home);
}

static void enter(void) { asking = 0; }

void darkroom_start(int at_once)
{
    first = !at_once && lab_may_sleep();
    if (!first) lab_do(LAB_DEVELOP);
    ui_go(&darkroom);
}

/* A roll that was cut off in the middle has been looked at already. */
void darkroom_go(void)
{
    int i, fresh = 0;
    for (i = 0; i < ROLLS; i++) {
        const roll *r = &st.r[i];
        if (r->number && ((r->is == ROLL_WAITING && !r->done) || (r->is == ROLL_LOADED && r->frames + new_photos))) fresh = 1;
    }
    if (st.set.sheet && fresh) ui_go(&contact); else darkroom_start(0);
}

/* One picture a second is plenty: drawing takes time from developing. */
static int calm(void) { return lab_busy() ? 1000 : 0; }

const screen darkroom = { enter, draw, key, calm, NULL };
