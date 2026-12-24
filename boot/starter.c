/*
 * starter.c - Filmback's resident part: hooks the buttons, looks after
 * failed starts, and loads the main program.
 *
 * The rule for everything here: when in doubt, do nothing, because then the
 * camera is simply a 5D.
 *
 *   - no main program, or one whose checksum is wrong: try the previous
 *     version; without one, plain Canon.
 *   - a start that didn't finish: the next one is plain Canon. The one
 *     after that uses the previous version, if there is one.
 *   - the trash button, tapped three times while the camera starts: plain
 *     Canon. Once is what somebody does who wants Filmback and is quick.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "starter.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

/* ---------------------------------------------------------------------- */

fb_starter us __attribute__((section(".interface"))) = { .magic = STARTER_MAGIC, .version = STARTER_VERSION };

static volatile int trash;              /* taps since the camera started  */
static volatile int going_off;          /* switched off, or falling asleep  */

/* What happened, for START.TXT: a word, and a number in hex. */
static char said[1200];
static uint32_t said_n;
static volatile uint32_t early[12];     /* the first events: type and number */
static volatile uint32_t early_n;

static void say(const char *what, uint32_t x)
{
    int i;
    if (said_n > sizeof said - 60) return;
    while (*what) said[said_n++] = *what++;
    said[said_n++] = ' ';
    for (i = 28; i >= 0; i -= 4) said[said_n++] = "0123456789ABCDEF"[x >> i & 15];
    said[said_n++] = '\n';
}

/* ------------------------------------------------- Canon's button task */

/* Canon's own loop, as Magic Lantern found it, with a look at each button
 * first. It replaces Canon's task because that one can't be hooked. */
static void gui_task(void) __attribute__((used));
TASK(gui_task)
static void gui_task(void)
{
    for (;;) {
        struct event *e = NULL;
        msg_queue_receive((struct msg_queue *)MEM(GUI_QUEUE), &e, 0);
        take_semaphore((struct semaphore *)MEM(GUI_SEM), 0);
        if (!e) goto next;
        if (early_n < COUNT(early)) early[early_n++] = e->type << 16 | (e->param & 0xFFFF);

        if (e->type == 0) {
            us.presses++;
            if (e->param == B_TRASH) trash++;
            if (us.button && us.button(e)) goto next;
        }
        switch (e->type) {
        case 0:
            if (MEM(0x1BCC) == 1 && e->param != 0x1C && e->param != 0x1A && e->param != 0x1E &&
                e->param != 0x1F && e->param != 0x31 && e->param != 0x37) break;
            gui_massive_event_loop(e->param, e->obj, e->arg);
            break;
        case 1:
            if (MEM(0x1BCC) == 1 && e->param != 4) break;
            if (e->param == 4) {
                gui_massive_event_loop2(0x12, 0, 0);
                if (MEM(0x1BD4)) unknown_gui_function(MEM(0x1BD4), e->param);
            }
            GUI_ChangeMode(e->param);
            break;
        case 2:
            if (MEM(0x1BCC) == 1 && e->param != 0x11 && e->param != 0xF && e->param != 0x10 && e->param != 0x14) break;
            gui_massive_event_loop2(e->param, e->obj, e->arg);
            break;
        case 3:
            if (e->param == 0xD) { MEM(0x1BCC) = 0; break; }
            if (e->param == 0xE) { going_off = 1; if (us.off) us.off(); }
            if (MEM(0x1BCC) == 1 && e->param != 6 && e->param != 7 && e->param != 0 && e->param != 1 &&
                e->param != 5 && e->param != 3 && e->param != 0xE) break;
            other_gui_post_event(e->param, e->obj, e->arg);
            break;
        }
next:
        give_semaphore((struct semaphore *)MEM(GUI_SEM));
    }
}

/* What Canon calls when the rear dial turns, among other things. */
static int gui_switch(int a, int b, int c, int d)
{
    if (a == 133 && us.dial && us.dial((int8_t)b)) return 0;
    return bindGUISwitchCBR(a, b, c, d);
}

/* How far it got. With WATCH, a task of its own shows that with the blue
 * light all the time, and so also when something hangs. */
static volatile int step;

#ifdef WATCH
static void watch(void) __attribute__((used));
TASK(watch)
static void watch(void)
{
    int k, i, n;
    for (k = 0; k < 14; k++) {
        n = step;
        for (i = 0; i < n; i++) { LED_BLUE = LED_ON; msleep(250); LED_BLUE = LED_OFF; msleep(350); }
        msleep(2000);
    }
    for (;;) msleep(60000);
}
#endif

/* 0: Canon's button task never came to rest. */
static int hook_buttons(void)
{
    static const char name[] = "GuiMainTask";
    uint32_t task; int i;
    for (i = 0; (task = QueryTaskByName(name)) == 25; i++) { if (i == 100) return 0; msleep(100); }
    say("button task", task);
    step = 2;
    /* only while it is idle: nothing waiting, nobody inside */
    for (i = 0; MEM(MEM(GUI_SEM) + 8) != 1 || MEM(MEM(GUI_QUEUE) + 0x18) != 0; i++) {
        if (i == 100) {
            say("semaphore", MEM(GUI_SEM)); say(" count", MEM(MEM(GUI_SEM) + 8));
            say("queue", MEM(GUI_QUEUE)); say(" waiting", MEM(MEM(GUI_QUEUE) + 0x18));
            return 0;
        }
        msleep(100);
    }
    take_semaphore((struct semaphore *)MEM(GUI_SEM), 0);
    DeleteTask(task);
    task_create(name, 0x17, STACK, gui_task_begins, 0);
    MEM(GUI_CBR) = (uint32_t)gui_switch;
    give_semaphore((struct semaphore *)MEM(GUI_SEM));
    return 1;
}

/* ------------------------------------------------------------ the card */

#define PIECE 16384
static uint8_t *bounce;                 /* what the card writes to, read past the cache */

/* n bytes at off into bounce. Canon's reads can come back short, or empty,
 * while the card is busy. */
static int read_at(int h, uint32_t off, uint32_t n)
{
    uint32_t have = 0; int idle = 0;
    while (have < n) {
        int got;
        if (FIO_SeekFile(h, (int32_t)(off + have), 0) < 0) return 0;
        got = FIO_ReadFile(h, bounce + have, n - have);
        if (got < 0 || (uint32_t)got > n - have) return 0;
        have += (uint32_t)got;
        if (got) { idle = 0; continue; }
        if (++idle > 50) return 0;
        msleep(10);
    }
    return 1;
}

/* A file's size; 0 if there is none. What the function returns has not been
 * seen written down anywhere, so only the size it fills in counts. */
static uint32_t size_of(const char *path);

/* Asked in two ways, in case one of them isn't what we take it for. */
static int is_there(const char *path)
{
    int h;
    if (size_of(path)) return 1;
    h = FIO_OpenFile(path, 0);
    if (h == -1) return 0;
    FIO_CloseFile(h);
    return 1;
}

static uint32_t size_of(const char *path)
{
    uint32_t n = ~0u;
    FIO_GetFileSize(path, &n);
    return n == ~0u ? 0 : n;
}

static uint32_t crc(uint32_t c, const uint8_t *p, uint32_t n)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    c = ~c;
    while (n--) { c ^= *p++; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; }
    return ~c;
}

/* Loads a main program into place. Returns its checksum, 0 if it is no good. */
static uint32_t load(const char *path, fb_main *head)
{
    uint32_t size = size_of(path), off, n, c = 0, i; int h; uint8_t *to = (uint8_t *)MAIN_AT;
    say("load, size", size);
    h = FIO_OpenFile(path, 0);
    say(" handle", (uint32_t)h);
    if (h == -1) return 0;
    if (!size) {                        /* then the file has to say it itself */
        if (read_at(h, 0, sizeof *head)) size = ((fb_main *)bounce)->size;
        say(" size in the file", size);
    }
    if (size <= sizeof *head || size > MAIN_END - MAIN_AT) { FIO_CloseFile(h); return 0; }
    for (off = 0; off < size; off += n) {
        n = size - off < PIECE ? size - off : PIECE;
        if (!read_at(h, off, n)) break;
        for (i = 0; i < n; i++) to[off + i] = bounce[i];
        if (!off) {
            for (i = 0; i < sizeof *head; i++) ((uint8_t *)head)[i] = bounce[i];
            if (head->magic != MAIN_MAGIC || head->at != MAIN_AT || head->size != size ||
                head->bss < MAIN_AT || head->bss_end > MAIN_END || head->bss > head->bss_end ||
                (uint32_t)head->entry < MAIN_AT || (uint32_t)head->entry >= MAIN_AT + size) break;
            c = crc(0, to + sizeof *head, n - sizeof *head);
        } else c = crc(c, to + off, n);
    }
    FIO_CloseFile(h);
    say(" read", off); say(" sum", c); say(" should be", head->check);
    return off == size && c == head->check && c ? c : 0;
}

/* Only the checksum a file claims to have. */
static uint32_t peek(const char *path)
{
    uint32_t c = 0; int h = FIO_OpenFile(path, 0);
    if (h == -1) return 0;
    if (read_at(h, 0, sizeof(fb_main))) {
        fb_main m; uint32_t i;
        for (i = 0; i < sizeof m; i++) ((uint8_t *)&m)[i] = bounce[i];
        if (m.magic == MAIN_MAGIC) c = m.check;
    }
    FIO_CloseFile(h);
    return c;
}

static void guard_read(fb_guard *g)
{
    int h = FIO_OpenFile(GUARD_FILE, 0); uint32_t i;
    g->starting = g->failed = 0;
    if (h == -1) return;
    if (read_at(h, 0, sizeof *g)) for (i = 0; i < sizeof *g; i++) ((uint8_t *)g)[i] = bounce[i];
    FIO_CloseFile(h);
    if (g->magic != GUARD_MAGIC) g->starting = g->failed = 0;
}

static int guard_write(fb_guard *g)
{
    int h, ok; uint32_t i;
    if (!g->starting && !g->failed) { FIO_RemoveFile(GUARD_FILE); return 1; }
    g->magic = GUARD_MAGIC; g->spare = 0;
    for (i = 0; i < sizeof *g; i++) bounce[i] = ((uint8_t *)g)[i];
    h = FIO_CreateFile(GUARD_FILE);
    if (h == -1) return 0;
    ok = FIO_WriteFile(h, bounce, sizeof *g) == (int)sizeof *g;
    FIO_CloseFile(h);
    return ok;
}

/* Out of the data cache, and into memory. */
static void flush(uint32_t from, uint32_t to)
{
    uint32_t a;
    for (a = from & ~31u; a < to; a += 32) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" : : "r"(a));
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0));
}

/* The new program is data so far. */
static void code_ready(uint32_t from, uint32_t to)
{
    flush(from, to);
    __asm__ volatile ("mcr p15, 0, %0, c7, c5, 0" : : "r"(0));     /* forget old instructions */
}

/* The sign of a switch-off was found by watching, not from a manual: if the
 * camera is still on some seconds later, it was something else. */
static void really_off(void) { msleep(4000); going_off = 0; }

/* --------------------------------------------------------- our one task */

static int start_main(int hooked_at)
{
    fb_guard g; fb_main m; uint32_t c, was, a; int i;

    /* the card can take a moment */
    for (i = 0; i < 50 && !is_there(MAIN_FILE) && !is_there(PREVIOUS_FILE); i++) msleep(100);
    say("looked for the file, times", (uint32_t)i);
    step = 6;
    if (i == 50) return NO_FILE;

    guard_read(&g);
    if (g.starting) {
        /* The last start never got to the end. If that program is still
         * here, leave the camera alone this time. */
        was = g.starting; g.starting = 0;
        if (was == peek(MAIN_FILE) || was == peek(PREVIOUS_FILE)) {
            g.failed = was;
            guard_write(&g);
            return LAST_FAILED;
        }
        g.failed = 0;
    }

    us.how = START_NORMAL;
    c = load(MAIN_FILE, &m);
    if (!c || c == g.failed) {
        uint32_t p = load(PREVIOUS_FILE, &m);
        if (p && p != g.failed) { c = p; us.how = START_PREVIOUS; }
        else {
            c = load(MAIN_FILE, &m);        /* it may have been a one-off */
            us.how = START_AFTER_FAIL;
        }
    }
    if (!c) return BAD_FILE;

    /* somebody has begun to tap trash: time for the rest */
    while (trash && trash < 3 && (int)tickGet() - hooked_at < 120) msleep(20);
    /* and switched off again before anyone was listening for it: the camera
     * would be gone by now. Reading the real program takes about as long. */
    while ((int)tickGet() - hooked_at < 25) msleep(20);
    if (going_off) really_off();
    if (trash >= 3) return TRASH_HELD;

    step = 7;
    g.starting = c;
    if (!guard_write(&g)) return NO_NOTE;       /* no way to tell if it fails: don't */
    for (a = m.bss; a < m.bss_end; a += 4) *(uint32_t *)a = 0;
    code_ready(MAIN_AT, MAIN_AT + m.size);
    us.main_check = c;
    step = 8;
    m.entry(&us);
    step = 9;

    for (i = 0, was = us.pulse; i < 200 && !us.well && !going_off; i++) {
        msleep(50);
        if (us.pulse != was) { was = us.pulse; i = 0; }
    }
    if (!us.well && !going_off) return NOT_WELL;        /* the next start will know */
    g.starting = 0;
    if (us.well && g.failed == c) g.failed = 0;
    guard_write(&g);
    step = 0;
    return 0;
}

/* Why nothing happens: in a file, and with the blue light. */
static void tell(int why)
{
    int h, i, k;
    say("gave up, reason", (uint32_t)why);
    step = 0;
    say("how", us.how); say("button presses", us.presses);
    for (i = 0; i < (int)early_n; i++) say("event", early[i]);
    if (bounce && !going_off) {
        for (i = 0; i < (int)said_n; i++) bounce[i] = (uint8_t)said[i];
        h = FIO_CreateFile(TRACE_FILE);
        if (h != -1) { FIO_WriteFile(h, bounce, said_n); FIO_CloseFile(h); }
    }
    for (k = 0; k < 3; k++) {
        msleep(1500);
        for (i = 0; i < why && !going_off; i++) { LED_BLUE = LED_ON; msleep(250); LED_BLUE = LED_OFF; msleep(350); }
    }
}

void starter(void)
{
    void *lent; int hooked_at, why, hooked; uint32_t a;
    LED_BLUE = LED_ON;
    step = 1;
    msleep(200);
    hooked = hook_buttons();
    LED_BLUE = LED_OFF;
    step = 3;
#ifdef WATCH
    task_create("FilmWatch", 0x1E, STACK, watch_begins, 0);
#endif
    /* Canon may not have the card's side of things running yet, and a call
     * into it could then wait for ever. Magic Lantern's build lets some time
     * pass here as well. */
    msleep(200);
    step = 4;
    hooked_at = (int)tickGet();
    lent = AllocateMemory(PIECE + 64);
    say("starter", STARTER_VERSION); say("memory at", (uint32_t)lent);
    if (!lent) { tell(NO_MEMORY); return; }
    a = ((uint32_t)lent + 31) & ~31u;
    flush(a, a + PIECE);                /* whoever had it before may have left things in the cache */
    bounce = (uint8_t *)(a | UNCACHED);
    step = 5;
    why = hooked ? start_main(hooked_at) : NO_BUTTONS;
    if (why) tell(why);
    else if (is_there(TRACE_FILE)) FIO_RemoveFile(TRACE_FILE);      /* that is over */
    FreeMemory(lent);
}
