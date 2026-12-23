/*
 * setup.c - the settings. Each saves as it changes.
 *
 * To add one: a field in settings (app.h), a line in the table here, and
 * the code that looks at it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "list.h"

typedef struct { const char *name, *about; uint8_t *v; const char *how[3]; } item;

static const item items[] = {
    { "Prints", "About 3 MB a print, or about 2. Hard to tell apart.", &st.set.quality, { "Finest", "Smaller files" } },
    { "White balance", "The film" S_QUOTE "s: daylight film turns lamps orange, as it did.", &st.set.wb, { "The camera" S_QUOTE "s", "The film" S_QUOTE "s" } },
    { "Even out brightness", "Lifts dark photos, calms bright ones, as photo labs did.", &st.set.even, { "Off", "On" } },
    { "Grain", "", &st.set.no_grain, { "On", "Off" } },
    { "Glow around lights", "Only some films have it.", &st.set.no_glow, { "On", "Off" } },
    { "Prints go", "Beside the raws, Canon" S_QUOTE "s own playback can find them.", &st.set.beside, { "In a folder for each roll", "Beside the raws" } },
    { "Light when a roll is full", "The blue light blinks after the last frame.", &st.set.no_blink, { "On", "Off" } },
    { "Stay awake to develop", "New on this camera, so off at first. See the help.", &st.set.awake, { "Off", "On" } },
    { "MENU opens", "From Filmback, MENU always goes on to Canon" S_QUOTE "s menu.", &st.set.menu_is_canon, { "Filmback", "Canon" S_QUOTE "s menu" } },
    { "Detailed log", "For finding faults. Writes to the card more often.", &st.set.detail, { "Off", "On" } },
};
enum { N = COUNT(items) + 1 };
static list l;

static void draw(void)
{
    int i;
    list_title("Settings", "Filmback " VERSION);
    list_scroll(&l, N);
    for (i = 0; i < COUNT(items); i++) list_row(&l, i, items[i].name, items[i].how[*items[i].v ? 1 : 0], GRAY);
    list_row(&l, i, "Help and faults", NULL, GRAY);
    d_text(24, 226, F_SMALL, GRAY, l.at < COUNT(items) ? items[l.at].about : "How it works, a report, a copy of the camera" S_QUOTE "s ROM.");
}

static void key(int k)
{
    if (list_key(&l, k, N)) return;
    if (k == K_BACK) { ui_back(); return; }
    if (l.at == COUNT(items)) { if (k == K_SET || k == K_RIGHT) ui_go(&help); else if (k == K_LEFT) ui_back(); return; }
    if (k == K_SET || k == K_LEFT || k == K_RIGHT) { uint8_t *v = items[l.at].v; *v = !*v; state_save(); }
}

const screen setup = { NULL, draw, key, NULL };
