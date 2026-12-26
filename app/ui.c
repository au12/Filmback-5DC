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
int ui_opened, ui_alone;

enum { NOTHING, OPEN, LEAVE, CANON, GO_ON };
static volatile int want;
static volatile uint32_t alive;         /* now(), as of the last round    */
static uint32_t started, opened;        /* now(), when that was           */
static volatile int touched;            /* a button or a dial, since the camera started */

/* The screen is coming on for us, or shows the start picture. Who asked for it? */
enum { NOBODY, A_BUTTON, THE_START };
static volatile int asked;
static volatile uint32_t asked_at;      /* now(), when that was           */
static int stuck;                       /* Canon's menu didn't close when told to */

static volatile uint8_t keys[32];
static volatile uint32_t key_in, key_out;
static struct semaphore *wake;

static const screen *stack[8];
static int depth;
static int dirty, moves;

/* ---------------------------------------- called in Canon's button task:
 * take a note, wake somebody, leave */

static int post(int k)
{
    if (key_in - key_out < COUNT(keys)) { keys[key_in % COUNT(keys)] = (uint8_t)k; key_in++; }
    give_semaphore(wake);
    return 1;
}

static int opens(int p) { return p == B_TRASH || (p == B_MENU && !st.set.menu_is_canon); }

/* Before a page is open: Canon must not get these, its menu is there already.
 * They end the start picture, and do nothing else. If it came by itself, the
 * buttons that open something open it. */
static int early_button(int p)
{
    if (now() - asked_at > 6000) { asked = NOBODY; return 0; }          /* it hangs: they are the camera's again */
    if (p == B_ZOOM_IN + 1 || p == B_ZOOM_OUT + 1 || p == B_PRINT + 1 || p == B_RELEASE) return 1;     /* let go */
    if (p == B_PLAY) { asked = NOBODY; return 0; }          /* playback always works */
    want = opens(p) ? OPEN : asked == A_BUTTON ? GO_ON : p == B_MENU ? CANON : LEAVE;
    give_semaphore(wake);
    return 1;
}

int ui_button(struct event *e)
{
    static const uint8_t k[] = { K_PREV, K_NEXT, K_SET, K_BACK, K_INFO, K_INFO };
    int p = e->param;
    if (going_off || e->arg == FAKE_BUTTON) return 0;       /* that press was ours, for Canon */
    if (p < 0 || p > B_DOWN) return 0;                      /* not a button   */
    touched = 1;

    if (!ui_open) {
        if (asked) return early_button(p);
        /* While Canon shows something, the buttons are Canon's: erasing in
         * playback, or right after a photo. */
        if (DISPLAY_IS_ON) return 0;
        if (want == OPEN) return p == B_TRASH || p == B_MENU;
        if (opens(p)) {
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
    if (!clicks) return 0;
    touched = 1;
    if (!ui_open && asked) return early_button(B_DIAL_UP);
    if (!ui_open || !DISPLAY_IS_ON) return 0;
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
void ui_soon(void) { moves = 1; }
void ui_leave(void) { want = LEAVE; }
void ui_canon_menu(void) { want = CANON; }

/* ---------------------------------------------------- the back screen */

static void press_menu(void) { if (!going_off) GUI_Control(B_MENU, 0, FAKE_BUTTON, 0); }

static int goes_dark(uint32_t ms)
{
    uint32_t t = now();
    while (now() - t < ms && !going_off) {
        if (!DISPLAY_IS_ON) return 1;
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

/* The starter waits for this: until then, a start counts as one that failed. */
static void up_and_well(void)
{
    if (boot->well || !looks || now() - started < 1000) return;
    if (stuck && DISPLAY_IS_ON) return;
    boot->well = 1;
    note("up and well");
    if (st.set.picture_went == PICTURE_TRYING) { st.set.picture_went = PICTURE_FINE; state_save(); }
    if (last_photo) return;             /* somebody is taking pictures: the card is Canon's. It keeps until the next start */
    log_save();
    lab_do(LAB_KEEP);
}

static int fit(void)
{
    if (intact()) return 1;
    boot->button = NULL; boot->dial = NULL;     /* no telling what it would do: a plain 5D it is */
    return 0;
}

/* Canon draws its menu bit by bit when it opens, and now and then later. So
 * for the first moments the page goes over it again and again, the way Magic
 * Lantern does it. */
static int again(uint32_t since) { return now() - since < 400 ? 20 : 250; }

/* Is there a full roll that nobody has been told of? */
static int is_full(uint16_t *number)
{
    roll r;
    if (st.set.full == FULL_NOTHING || !roll_get(0, &r) || !r.length || r.frames + new_photos < r.length) return 0;
    if (number) *number = r.number;
    return r.number != (st.set.full_seen[0] | st.set.full_seen[1] << 8);
}

/* The screen is on: from now on it is Filmback's. */
static void begin(int alone)
{
    opened = alive = now();
    lab.hold = 0;
    ui_opened++; ui_alone = alone;
    if (lab_busy()) ui_only(&darkroom);
    else if (!st.set.seen) ui_only(&welcome);
    else if (is_full(NULL)) ui_only(&full);
    else ui_only(&home);
    ui_open = 1;
    draw();
}

static void closed(void)
{
    ui_open = 0;
    big.on = 0;
    layer_back();
    lab.hold = 1;                       /* taking pictures comes first    */
}

static void leave(int then_canon)
{
    closed();
    if (DISPLAY_IS_ON) press_menu();
    if (!goes_dark(1000)) { stuck = !going_off; return; }
    if (!then_canon) return;
    msleep(50);
    press_menu();
}

/* ---------------------------------------------------- the start picture
 * The frame of film on the camera's screen in the icon, on the real one.
 *
 * It shows for a second when Filmback is opened for the first time since the
 * camera was switched on, and in that second the card is looked through.
 *
 * Or, if that has been set, when the camera itself starts. Then the screen
 * comes on without anybody having pressed a button, and as far as we know
 * nobody has done that on a 5D before. So it is off at first, and:
 *
 *   - who has begun to do something by then doesn't get it. Waking up is a
 *     start as well, and there may be a finger on the shutter button.
 *   - the start counts as a good one when Canon's menu has closed again.
 *   - after a start that didn't finish, there won't be another with it. */

static void ask(int who)
{
    asked_at = now();
    asked = who;
    press_menu();
}

/* Waits for the screen. If it is overdue and a button is pressed, Canon must
 * have ignored us: then the button counts. */
static int comes_on(uint32_t ms)
{
    while (asked && !going_off && now() - asked_at < ms) {
        if (DISPLAY_IS_ON && BITMAP_READY && OVERLAY) return 1;
        if (want && want != GO_ON && now() - asked_at > 1000) break;
        msleep(10);
    }
    if (asked && !going_off) note("the screen did not come on");
    return 0;
}

/* PLAY makes it Canon's, and so does a half-press, which switches it off. A
 * new photo doesn't tell: that can be one from before, only now on the card. */
static int still_ours(void) { return asked && DISPLAY_IS_ON && !going_off; }

/* The screen has come on. Shows the start picture for so long, and returns
 * what comes next, or NOTHING if the screen is somebody else's. */
static int picture(uint32_t ms)
{
    uint32_t t = now(), drawn = t - 1000; int w;
    while (still_ours() && !want && now() - t < ms) {
        if (now() - drawn >= (uint32_t)again(t)) { d_show(0); drawn = now(); }
        take_semaphore(wake, 20);
    }
    if (!still_ours()) return NOTHING;
    w = want; want = NOTHING;
    return w ? w : GO_ON;
}

static void open(void)
{
    static int before;
    int with = !before && st.set.picture == PICTURE_OPENING; uint32_t t = now();
    if (!fit()) return;
    if (with) d_start();                /* before the screen is on, so that it is there at once */
    ask(A_BUTTON);
    if (comes_on(2000)) {
        if (!before++) note("the screen came on in %d ms", (int)(now() - t));
        if (!lab_busy()) lab_do(LAB_LOOK);
        if (picture(with ? 1000 : 0)) begin(0);
    }
    asked = NOBODY;
}

static void picture_at_start(void)
{
    int w = NOTHING;
    if (boot->how != START_NORMAL || st.set.picture_went) {
        st.set.picture = PICTURE_OPENING; st.set.picture_went = PICTURE_FAILED;
        state_save();
        note("a start did not finish: no more start pictures by themselves");
        return;
    }
    /* the starter falls back on the previous version, which may know nothing
     * of this: leave a word for when this one is started again */
    if (!kept()) { st.set.picture_went = PICTURE_TRYING; state_save(); }
    while (!boot->button) msleep(10);   /* they are hooked up a moment later */
    if (touched || last_photo || DISPLAY_IS_ON || going_off) { note("no start picture: the camera is in use"); return; }

    d_start();
    ask(THE_START);
    if (comes_on(3000)) {
        note("the screen came on by itself in %d ms", (int)(now() - asked_at));
        w = picture(1500);
    }
    if (w == OPEN && fit()) begin(0);
    asked = NOBODY;
    if (w && !ui_open) leave(w == CANON);
}

/* When a roll is full, the blue light blinks. Then the screen comes on and says
 * so, and stays on until somebody presses something, or it develops the roll. Taking pictures comes
 * first: it waits until no photo is being looked at, the camera has been left
 * alone for a while and the card's light is out, because a burst takes long to
 * save. A finger on the shutter button ends it. */
static void when_full(void)
{
    static uint16_t told, shown; static int tries; uint16_t n = 0; int i;
    if (st.set.full == FULL_NOTHING || !last_photo || now() - last_photo < 1500 || !is_full(&n)) return;
    if (n != told) {
        told = n; tries = 0;
        for (i = 0; i < 6 && !going_off; i++) { LED_BLUE = LED_ON; msleep(120); LED_BLUE = LED_OFF; msleep(120); }
        return;
    }
    if (now() - last_photo < 8000 || (LED_CARD == LED_ON && now() - last_photo < 60000)) return;
    if (st.set.full == FULL_LIGHT || n == shown || tries == 3 || DISPLAY_IS_ON || going_off || !fit()) return;
    tries++;
    ask(A_BUTTON);
    if (comes_on(2000)) {
        shown = n;
        lab_do(LAB_LOOK);
        if (picture(0)) begin(1);
    }
    asked = NOBODY;
}

static void ui_task(void) __attribute__((used));
TASK(ui_task)
static void ui_task(void)
{
    uint32_t drawn = 0, shown = 0;
    int news = 0;

    started = now();
    state_load();
    lab_do(LAB_FILMS);
    lab_do(LAB_LOOK);
    if (st.set.picture == PICTURE_STARTING) picture_at_start();

    for (;;) {
        int w; const screen *s;
        take_semaphore(wake, !ui_open ? 250 : moves ? 30 : MIN(again(opened), 50));
        alive = now();
        if (going_off) { ui_open = 0; false_alarm(); continue; }

        up_and_well();
        w = want; want = NOTHING;
        if (ui_open && !DISPLAY_IS_ON) closed();
        if (!ui_open) {
            lab.hold = 1;
            key_out = key_in;
            if (w == OPEN) open();
            else when_full();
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

        if (stack[depth - 1]->round && stack[depth - 1]->round()) dirty = 1;
        s = stack[depth - 1];
        if (news != lab.news && now() - drawn >= (uint32_t)(s->calm ? s->calm() : 0)) dirty = 1;
        dirty |= moves; moves = 0;
        if (dirty) { news = lab.news; draw(); drawn = shown = now(); }
        else if (now() - shown >= (uint32_t)again(opened)) { d_show(0); shown = now(); }
    }
}

void ui_start(void)
{
    wake = create_named_semaphore("FbWake", 0);
    lab.hold = 1;
    task_create("FilmbackUI", 0x1A, STACK, ui_task_begins, 0);
}
