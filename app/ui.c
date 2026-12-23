/*
 * ui.c - the screen and its buttons.
 *
 * Filmback never switches the back screen on or off itself. It presses MENU
 * on Canon's behalf: Canon opens its menu, in the order it likes, and
 * Filmback draws over it. Closing works the same way round. This is how
 * Magic Lantern has done it on this camera for many years.
 *
 * Whenever Canon takes the screen back - a half-press of the shutter button,
 * PLAY, falling asleep - Filmback is simply closed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

volatile int ui_open;                   /* our page is what the screen shows */
int ui_opened;

enum { NOTHING, OPEN, LEAVE, CANON };
static volatile int want;
static volatile uint32_t alive;         /* now(), as of the last round    */

static volatile uint8_t keys[32];
static volatile uint32_t key_in, key_out;
static struct semaphore *wake;

static const screen *stack[8];
static int depth;
static int dirty;

/* ---------------------------------------- called in Canon's button task:
 * take a note, wake somebody, leave */

static int post(int k)
{
    if (key_in - key_out < COUNT(keys)) { keys[key_in % COUNT(keys)] = (uint8_t)k; key_in++; }
    give_semaphore(wake);
    return 1;
}

int ui_button(struct event *e)
{
    static const uint8_t k[] = { K_PREV, K_NEXT, K_SET, K_BACK, K_INFO, K_INFO };
    int p = e->param;
    if (going_off || e->arg == FAKE_BUTTON) return 0;       /* that press was ours, for Canon */
    if (p < 0 || p > B_DOWN) return 0;                      /* not a button   */

    if (!ui_open) {
        /* While Canon shows something, the buttons are Canon's: erasing in
         * playback, or right after a photo. */
        if (DISPLAY_IS_ON) return 0;
        if (want == OPEN) return p == B_TRASH || p == B_MENU;
        if (p == B_TRASH || (p == B_MENU && !st.set.menu_is_canon)) {
            want = OPEN; key_out = key_in;
            give_semaphore(wake);
            return 1;
        }
        return 0;
    }

    /* if the screens have hung, the buttons go back to the camera */
    if (now() - alive > 6000) { ui_open = 0; return 0; }
    if (!DISPLAY_IS_ON) return 0;

    if (p == B_PLAY) { ui_open = 0; give_semaphore(wake); return 0; }       /* playback always works */
    if (p == B_TRASH) { want = LEAVE; give_semaphore(wake); return 1; }
    if (p < COUNT(k)) return post(k[p]);
    if (p == B_UP || p == B_UP_LEFT || p == B_UP_RIGHT) return post(K_UP);
    if (p == B_DOWN || p == B_DOWN_LEFT || p == B_DOWN_RIGHT) return post(K_DOWN);
    if (p == B_LEFT) return post(K_LEFT);
    if (p == B_RIGHT) return post(K_RIGHT);
    return 1;                                               /* not Canon's either */
}

int ui_dial(int clicks)
{
    if (!ui_open || !DISPLAY_IS_ON || !clicks) return 0;
    for (; clicks > 0; clicks--) post(K_NEXT);
    for (; clicks < 0; clicks++) post(K_PREV);
    return 1;
}

/* ------------------------------------------------------------- screens */

static void enter(void)
{
    if (stack[depth - 1]->enter) stack[depth - 1]->enter();
    dirty = 1;
}

void ui_go(const screen *s) { if (depth < COUNT(stack)) stack[depth++] = s; enter(); }
void ui_only(const screen *s) { depth = 0; if (s != &home) stack[depth++] = &home; ui_go(s); }
void ui_back(void) { if (depth > 1) { depth--; enter(); } else ui_canon_menu(); }
void ui_redraw(void) { dirty = 1; }
void ui_leave(void) { want = LEAVE; }
void ui_canon_menu(void) { want = CANON; }

/* ---------------------------------------------------- the back screen */

static void press_menu(void) { if (!going_off) GUI_Control(B_MENU, 0, FAKE_BUTTON, 0); }

static int wait_for(int on, int ms)
{
    uint32_t t = now();
    while (now() - t < (uint32_t)ms && !going_off) {
        if (on ? DISPLAY_IS_ON && BITMAP_READY && OVERLAY : !DISPLAY_IS_ON) return 1;
        msleep(10);
    }
    return 0;
}

static void draw(void)
{
    dirty = 0;
    if (stack[depth - 1]->draw) stack[depth - 1]->draw();
    d_show(0);
}

static void open(void)
{
    if (!intact()) {                    /* no telling what it would do: a plain 5D it is */
        boot->button = NULL; boot->dial = NULL;
        return;
    }
    press_menu();
    if (!wait_for(1, 2000)) { note("the screen did not come on"); return; }
    lab.hold = 0;
    ui_opened++;
    if (lab_busy()) ui_only(&darkroom);
    else if (!st.set.seen) ui_only(&welcome);
    else ui_only(&home);
    ui_open = 1;
    if (!lab_busy()) lab_do(LAB_LOOK);
    draw();
}

static void closed(void)
{
    ui_open = 0;
    lab.hold = 1;                       /* taking pictures comes first    */
}

static void leave(int then_canon)
{
    closed();
    if (DISPLAY_IS_ON) press_menu();
    if (!wait_for(0, 1000) || !then_canon) return;
    msleep(50);
    press_menu();
}

/* A light when the roll is full, unless a photo is still being taken. */
static void blink_if_full(void)
{
    static uint16_t told; roll r; int i;
    if (st.set.no_blink || !new_photos || now() - last_photo < 1500 || !roll_get(0, &r)) return;
    if (!r.length || r.number == told || r.frames + new_photos < r.length) return;
    told = r.number;
    for (i = 0; i < 6 && !going_off; i++) { LED_BLUE = LED_ON; msleep(120); LED_BLUE = LED_OFF; msleep(120); }
}

static void ui_task(void) __attribute__((used));
TASK(ui_task)
static void ui_task(void)
{
    uint32_t started = now(), drawn = 0, shown = 0;
    int news = 0;

    state_load();
    lab_do(LAB_FILMS);
    lab_do(LAB_LOOK);

    for (;;) {
        int w; const screen *s;
        take_semaphore(wake, ui_open ? 50 : 250);
        alive = now();
        if (going_off) { ui_open = 0; false_alarm(); continue; }

        if (!boot->well && looks && now() - started > 1000) {
            boot->well = 1;             /* the starter was waiting for this */
            note("up and well");
            log_save();
            lab_do(LAB_KEEP);
        }

        w = want; want = NOTHING;
        if (ui_open && !DISPLAY_IS_ON) closed();
        if (!ui_open) {
            lab.hold = 1;
            key_out = key_in;
            if (w == OPEN) open();
            else blink_if_full();
            continue;
        }

        while (key_out != key_in && want == NOTHING) {
            int k = keys[key_out % COUNT(keys)];
            key_out++;
            if (stack[depth - 1]->key) stack[depth - 1]->key(k);
            dirty = 1;
        }
        if (want) w = want;
        want = NOTHING;
        if (w == LEAVE || w == CANON) { leave(w == CANON); continue; }

        s = stack[depth - 1];
        if (news != lab.news && now() - drawn >= (uint32_t)(s->calm ? s->calm() : 0)) dirty = 1;
        if (dirty) { news = lab.news; draw(); drawn = shown = now(); }
        else if (now() - shown > 250) { d_show(0); shown = now(); }
    }
}

void ui_start(void)
{
    wake = create_named_semaphore("FbWake", 0);
    lab.hold = 1;
    task_create("FilmbackUI", 0x1A, STACK, ui_task_begins, 0);
}
