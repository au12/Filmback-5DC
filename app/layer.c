/*
 * layer.c - Canon's own layer for photos, below the one for menus.
 *
 * It has true colors, 720 x 240 of them. Canon's playback uses it. Nobody that
 * we know of has ever used it for something else on a 5D, so all of this waits
 * behind a setting that is off, and there is a way back from every answer:
 *
 *   - Canon says no: the sixteen colors it is, until the camera is switched on
 *     again.
 *   - Canon had a photo of its own there before: it gets its place back as soon
 *     as ours isn't needed any more, unless it has taken it back by itself.
 *   - there was none: then ours stays, below the menu where nobody sees it, and
 *     so does the memory that it is in. It is used again the next time.
 *
 *   - it never comes back: the buttons are the camera's again after six seconds,
 *     and at the next start the setting is off.
 *
 * Both functions are called with what Canon calls them with, in the same order
 * (FF93C458 in firmware 1.1.1, RefreshImageVram). Nothing is stored in the camera.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

/* These are not in boot/canon.S, because nothing there is allowed to change. */
#define DisplayImagePhysicalScreen ((int (*)(const void *, int, int, int, int, void (*)(void *), void *))0xFFB0D9FCu)
#define ApplyDisplay               ((void (*)(void))0xFFB0E070u)
#define LAYER_IS                   MEM(0x00029634u)     /* the photo that is there now */

static void *block;                     /* what to give back              */
static uint8_t *ours;                   /* in it, past the cache          */
static uint32_t before;                 /* Canon's photo                  */
static int refused;

int layer_wanted(void) { return st.set.layer && !refused; }

/* In the lab. 0: there is none to be had. */
int layer_memory(void)
{
    uint32_t a;
    if (ours) return 1;
    block = AllocateMemory(LAYER_SIZE + 64);
    if (!block) { note("no memory for the photo layer"); return 0; }
    a = ((uint32_t)block + 31) & ~31u;
    cache_drop((void *)a, LAYER_SIZE);
    ours = (uint8_t *)(a | UNCACHED);
    return 1;
}

static int is_ours(void) { return ours && (LAYER_IS | UNCACHED) == (uint32_t)ours; }

/* In the lab, when the screen has let go. Never while the camera reads it. */
void layer_free(void)
{
    if (!ours || is_ours()) return;
    ours = NULL;
    FreeMemory(block);
}

/* A photo like the proof, as Canon has them: 6 bytes for 4 dots, blue, Y, red,
 * Y, Y, Y. Black is 16 and white 235, as in the menu's colors. */
void layer_make(viewer *v, int w, int h)
{
    enum { ROW = W * 3 / 2 };
    const uint8_t *yuv = v->yuv; uint8_t *line = v->room; int x, y, k;
    for (y = 0; y < H; y++) {
        int s = (y * 2 + 1) * h * 8 / VIEW_ROWS - 8, y0, y1, f; const uint8_t *a, *b, *cb, *cr; uint8_t *to = line;
        if (y >= VIEW_ROWS) {           /* below the line with the text: black */
            for (x = 0; x < W; x += 4, to += 6) { to[0] = to[2] = 0; to[1] = to[3] = to[4] = to[5] = 16; }
        } else {
            if (s < 0) s = 0;
            y0 = s >> 4; f = s & 15; y1 = MIN(y0 + 1, h - 1);
            a = yuv + y0 * w; b = yuv + y1 * w; cb = yuv + w * h + (y0 >> 1) * (w / 2); cr = cb + w * h / 4;
            for (x = 0; x < W; x += 4, to += 6) {
                static const uint8_t place[4] = { 1, 3, 4, 5 };
                int c = (x + 2) * w / W >> 1;
                to[0] = (uint8_t)((cb[c] - 128) * 224 / 255); to[2] = (uint8_t)((cr[c] - 128) * 224 / 255);
                for (k = 0; k < 4; k++) {
                    int at = (x + k) * w * 16 / W, p = at >> 4, g = at & 15, q = MIN(p + 1, w - 1);
                    int l = ((a[p] * (16 - g) + a[q] * g) * (16 - f) + (b[p] * (16 - g) + b[q] * g) * f + 128) >> 8;
                    to[place[k]] = (uint8_t)(16 + l * 219 / 255);
                }
            }
        }
        memcpy(ours + y * ROW, line, ROW);
    }
}

/* On the screen's side. 0: Canon didn't want it. */
int layer_show(void)
{
    int rc;
    if (!ours || !DISPLAY_IS_ON || going_off || is_ours()) return 1;
    before = LAYER_IS;
    if (st.set.layer_went != LAYER_WORKS) { st.set.layer_went = LAYER_TRYING; state_save(); }
    rc = DisplayImagePhysicalScreen((void *)((uint32_t)ours & ~UNCACHED), 0, 0, W, H, NULL, NULL);
    note("photo layer: %d, before it %x", rc, (unsigned)before);
    if (!(rc & 1)) ApplyDisplay(); else refused = 1;
    if (st.set.layer_went != LAYER_WORKS) { st.set.layer_went = refused ? LAYER_NEW : LAYER_WORKS; state_save(); }
    return !refused;
}

/* As it was before. */
void layer_back(void)
{
    if (!is_ours() || going_off) return;
    if (!before || (before & 1)) return;                    /* there was none: ours stays */
    if (DisplayImagePhysicalScreen((void *)before, 0, 0, W, H, NULL, NULL) & 1) return;
    ApplyDisplay();
}
