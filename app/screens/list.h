/*
 * list.h - the look of every list: rows with a title and how it stands.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_LIST_H
#define FB_LIST_H
#include "../app.h"

#define LIST_Y 44
#define LIST_STEP 26
#define LIST_ROWS 6

typedef struct { int at, top; } list;

static inline void list_title(const char *s, const char *right)
{
    d_clear(BLACK);
    d_text(24, 30, F_HEAD, WHITE, s);
    if (right) d_right(696, 28, F_SMALL, GRAY, right);
}

/* Moves the window so that the chosen row is in it. */
static inline void list_scroll(list *l, int n)
{
    if (l->at >= n) l->at = n ? n - 1 : 0;
    if (l->at < l->top) l->top = l->at;
    if (l->at >= l->top + LIST_ROWS) l->top = l->at - LIST_ROWS + 1;
    if (l->top) d_right(696, 40, F_SMALL, GRAY, S_DOTS);
    if (n > LIST_ROWS) {
        int h = LIST_ROWS * LIST_STEP;
        d_box(708, LIST_Y, 4, h, COAL);
        d_box(708, LIST_Y + h * l->top / n, 4, h * LIST_ROWS / n, SLATE);
    }
}

/* Row i of all; draws nothing if it is out of sight. */
static inline int list_row(const list *l, int i, const char *what, const char *how, int color)
{
    int y = LIST_Y + (i - l->top) * LIST_STEP, on = i == l->at;
    if (i < l->top || i >= l->top + LIST_ROWS) return 0;
    if (on) { d_round(12, y, 688, 25, 5, COAL); d_box(12, y + 4, 5, 17, ACCENT); }
    d_text(28, y + 18, F_BODY, on ? WHITE : MIST, what);
    if (how) d_right(686, y + 18, F_BODY, on && color == GRAY ? ACCENT : color, how);
    return 1;
}

static inline int list_key(list *l, int k, int n)
{
    if (!n) return 0;
    if (k == K_PREV || k == K_UP) l->at = (l->at + n - 1) % n;
    else if (k == K_NEXT || k == K_DOWN) l->at = (l->at + 1) % n;
    else return 0;
    return 1;
}

#endif
