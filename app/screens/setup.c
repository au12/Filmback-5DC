/*
 * setup.c - the settings. Each saves as it changes.
 *
 * To add one: a field in settings (app.h), a line in the table here, and
 * the code that looks at it.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "list.h"

typedef struct { const char *name, *about; uint8_t *v; const char *how[4]; } item;

static const item items[] = {
    { "Prints", "About 3 MB a print, or about 2. Hard to tell apart.", &st.set.quality, { "Finest", "Smaller files" } },
    { "White balance", "The film" S_QUOTE "s: daylight film turns lamps orange, as it did.", &st.set.wb, { "The camera" S_QUOTE "s", "The film" S_QUOTE "s" } },
    { "Even out brightness", "Lifts dark photos, calms bright ones, as photo labs did.", &st.set.even, { "Off", "On" } },
    { "Grain", "", &st.set.no_grain, { "On", "Off" } },
    { "Glow around lights", "Only some films have it.", &st.set.no_glow, { "On", "Off" } },
    { "Date on the print", "Burned into the corner, as a film camera" S_QUOTE "s date back did.", &st.set.stamp,
        { "Off", "Orange  " S_QUOTE "26 12 24", "Amber  12 24 " S_QUOTE "26", "Red dots  26.12.24" } },
    { "Prints go", "Beside the raws, Canon" S_QUOTE "s own playback can find them.", &st.set.beside, { "In a folder for each roll", "Beside the raws" } },
    { "When a roll is full", "", &st.set.full, { "Develop it", "Nothing", "Light only", "Light and screen" } },
    { "Before developing", "", &st.set.sheet, { "Nothing", "Contact sheet" } },
    { "Stay awake to develop", "No auto power off meanwhile, as when Canon erases photos.", &st.set.awake, { "Off", "On" } },
    { "Large photos", "In 16 colors, picked for each photo.", &st.set.layer, { "16 colors", "All colors" } },
    { "MENU opens", "From Filmback, MENU always goes on to Canon" S_QUOTE "s menu.", &st.set.menu_is_canon, { "Filmback", "Canon" S_QUOTE "s menu" } },
    { "Start picture", "The first time after switching on. Any button skips it.", &st.set.picture, { "When Filmback opens", "When the camera starts", "Off" } },
    { "Detailed log", "For finding faults. Writes to the card more often.", &st.set.detail, { "Off", "On" } },
};
enum { N = COUNT(items) + 1 };
static list l;

static int choices(const item *t) { return t->how[3] ? 4 : t->how[2] ? 3 : 2; }

/* The line at the bottom. */
static const char *about(void)
{
    if (l.at == COUNT(items)) return "How it works, a report, a copy of the camera" S_QUOTE "s ROM.";
    if (items[l.at].v == &st.set.picture) {
        if (st.set.picture_went == PICTURE_FAILED) return "A start with it failed. So it waits until Filmback opens.";
        if (st.set.picture == PICTURE_STARTING) return "And when it wakes up. New on this camera: try it first.";
        if (st.set.picture == PICTURE_OFF) return "";
    }
    if (items[l.at].v == &st.set.full) {
        static const char *const what[] = { "By itself, once you put the camera down. Any button stops it.", "", "The blue light blinks.", "The blue light blinks, and the screen says so." };
        return st.set.full == FULL_DEVELOPS && st.set.sheet ? "The screen says so. The contact sheet waits for you." : what[st.set.full];
    }
    if (items[l.at].v == &st.set.layer && !st.set.layer && st.set.layer_went == LAYER_FAILED) return "This camera didn" S_QUOTE "t come back from it. So it is off.";
    if (items[l.at].v == &st.set.layer && st.set.layer)
        return layer_wanted() ? "On Canon" S_QUOTE "s layer for photos. New on a 5D: try it first." : "This camera said no to that. So it is 16 colors.";
    if (items[l.at].v == &st.set.sheet) return st.set.sheet ? "Every frame, small. Leave some out, or make them lighter." : "A contact sheet shows every frame first, small, on its film.";
    return items[l.at].about;
}

static void draw(void)
{
    int i;
    list_title("Settings", "Filmback " VERSION);
    list_scroll(&l, N);
    for (i = 0; i < COUNT(items); i++) list_row(&l, i, items[i].name, items[i].how[MIN(*items[i].v, choices(&items[i]) - 1)], GRAY);
    list_row(&l, i, "Help and faults", NULL, GRAY);
    d_text(24, 226, F_SMALL, GRAY, about());
}

static void key(int k)
{
    if (list_key(&l, k, N)) return;
    if (k == K_BACK) { ui_back(); return; }
    if (l.at == COUNT(items)) { if (k == K_SET || k == K_RIGHT) ui_go(&help); else if (k == K_LEFT) ui_back(); return; }
    if (k == K_SET || k == K_LEFT || k == K_RIGHT) {
        const item *t = &items[l.at]; int n = choices(t);
        *t->v = (uint8_t)((MIN(*t->v, n - 1) + (k == K_LEFT ? n - 1 : 1)) % n);
        if (t->v == &st.set.layer) st.set.layer_went = LAYER_NEW;
        if (t->v == &st.set.picture) st.set.picture_went = PICTURE_FINE;
        state_save();
    }
}

const screen setup = { NULL, draw, key, NULL, NULL };
