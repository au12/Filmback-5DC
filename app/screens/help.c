/*
 * help.c - how it works, and what to do when it doesn't.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "list.h"

static const char *const pages[][2] = {
    { "Shoot", "Set the camera" S_QUOTE "s Quality to RAW and take photos as always. Nothing of Filmback runs while you do.\n"
      "Every raw taken after you load a film is a frame on that roll. When it is full, the blue light blinks. Put the camera down then, and it develops by itself." },
    { "Develop", "Develop turns the whole roll into full-size JPEGs, one after the other.\n"
      "Half-press the shutter button to take a photo. Developing waits, and goes on when you open Filmback again.\n"
      "The settings have a contact sheet, too: SET on a frame shows it large. Leave it out there, or make it lighter." },
    { "Falling asleep", "Developing takes a while. Switch on Stay awake to develop, in the settings, or set Auto power off to Off in Canon" S_QUOTE "s menu. Otherwise the camera falls asleep in the middle.\n"
      "Nothing is lost then: it goes on where it was." },
    { "Your files", "Raws are never changed. The prints are in DCIM, in a folder for each roll.\n"
      "Formatting the card in the camera removes Filmback as well: copy its files back, or keep a card for it." },
    { "Without Filmback", "Take the card out, or use one without Filmback, and the camera is a plain 5D.\n"
      "Tap the trash button three times while the camera starts to skip Filmback once." },
    { "Buttons", "Trash: opens and closes Filmback.\nMENU: back; from the first screen, Canon" S_QUOTE "s menu.\n"
      "Either dial or the joystick: choose. SET: do it.\nPLAY: Canon" S_QUOTE "s playback." },
};

enum { HOW, REPORT, ROM, N };
static list l;
static int page = -1, asked;

static void draw(void)
{
    char t[64];
    if (page >= 0) {
        put(t, sizeof t, "%d of %d", page + 1, COUNT(pages));
        list_title(pages[page][0], t);
        d_wrap(24, 62, 668, F_BODY, MIST, pages[page][1], 8);
        d_text(24, 226, F_SMALL, GRAY, "Dial: next page. MENU: back.");
        return;
    }
    list_title("Help and report", "Filmback " VERSION);
    list_scroll(&l, N);
    list_row(&l, HOW, "How it works", NULL, GRAY);
    list_row(&l, REPORT, "Write a report", asked == LAB_REPORT ? lab.doing == LAB_REPORT ? "Working" : lab.result ? "Failed" : "Saved" : NULL, GRAY);
    if (asked == LAB_ROM && lab.doing == LAB_ROM) put(t, sizeof t, "%d %%", lab.rows ? lab.row * 100 / lab.rows : 0);
    else put(t, sizeof t, "%s", asked == LAB_ROM ? lab.result ? "Failed" : "Saved" : "");
    list_row(&l, ROM, "Copy the camera" S_QUOTE "s ROM", t, GRAY);
    if (l.at == HOW) d_text(24, 150, F_BODY, MIST, "Six short pages.");
    if (l.at == REPORT) d_wrap(24, 150, 668, F_BODY, MIST, "Writes FILMBACK/REPORT.TXT: how the camera and Filmback are doing. Nothing personal goes in.", 3);
    if (l.at == ROM) d_wrap(24, 150, 668, F_BODY, MIST, "Only reads it, and writes FILMBACK/ROM1.BIN, 8 MB. It is Canon" S_QUOTE "s, and can hold your name and the serial number: don" S_QUOTE "t publish it.", 4);
}

static void key(int k)
{
    if (page >= 0) {
        if (k == K_NEXT || k == K_DOWN || k == K_RIGHT || k == K_SET) page = (page + 1) % COUNT(pages);
        else if (k == K_PREV || k == K_UP || k == K_LEFT) page = (page + COUNT(pages) - 1) % COUNT(pages);
        else page = -1;
        return;
    }
    if (list_key(&l, k, N)) return;
    if (k == K_BACK || k == K_LEFT) { ui_back(); return; }
    if (k != K_SET && k != K_RIGHT) return;
    if (l.at == HOW) page = 0;
    else if (!lab.doing) { asked = l.at == ROM ? LAB_ROM : LAB_REPORT; lab_do(asked); }
}

static void enter(void) { page = -1; asked = 0; }

const screen help = { enter, draw, key, NULL, NULL };
