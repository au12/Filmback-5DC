/*
 * marks.c - which photos to leave out, and which to print lighter or darker.
 *
 * What the contact sheet is for. A mark belongs to the photo and not to its
 * roll, so that it still counts when the roll is printed again on another
 * film. Marks only count while the contact sheet is switched on: nothing is
 * ever left out that somebody hasn't seen.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define MARKS 512
#define FILE_IS DIR "/MARKS.DAT"
#define MAGIC 0x4B4D4246u               /* "FBMK" */

/* the photo << 7, MARK_OUT, thirds of a stop + 16 */
static struct { uint32_t magic, count, check, is[MARKS]; } box;
static int loaded, changed;

static int find(uint32_t key)
{
    uint32_t i;
    for (i = 0; i < box.count && box.is[i] >> 7 != key; i++) { }
    return i < box.count ? (int)i : -1;
}

void marks_load(void)
{
    int n;
    if (loaded) return;
    loaded = 1;
    n = card_read(FILE_IS, &box, sizeof box);
    if (n >= 12 && box.magic == MAGIC && box.count <= MARKS && n == (int)(12 + box.count * 4) && crc32(box.is, box.count * 4) == box.check) return;
    if (n >= 0) note("MARKS.DAT is damaged");
    box.count = 0;
}

int mark_ev(uint32_t key)  { int i = find(key); return i < 0 ? 0 : (int)(box.is[i] & 63) - 16; }
int mark_out(uint32_t key) { int i = find(key); return i >= 0 && (box.is[i] & MARK_OUT); }

void mark_set(uint32_t key, int ev, int out)
{
    int i = find(key);
    if (i < 0) {
        if (box.count == MARKS) { note("too many marks"); return; }
        i = (int)box.count;
        box.is[i] = key << 7 | 16; box.count++;
    }
    box.is[i] = key << 7 | (out ? MARK_OUT : 0) | (uint32_t)(MAX(-MARK_MOST, MIN(ev, MARK_MOST)) + 16);
    changed = 1;
}

/* Without those that say nothing, and those whose photo has been deleted. */
void marks_save(void)
{
    uint32_t i, k = 0;
    if (!changed || !photos) return;
    for (i = 0; i < box.count; i++) {
        uint32_t key = box.is[i] >> 7; int at = photo_after(key);
        if ((box.is[i] & 127) != 16 && at && photo[at - 1] == key) box.is[k++] = box.is[i];
    }
    box.count = k; box.magic = MAGIC; box.check = crc32(box.is, k * 4);
    if (card_write(FILE_IS, &box, 12 + k * 4)) changed = 0; else note("the marks could not be saved");
}
