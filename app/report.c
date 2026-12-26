/*
 * report.c - the log, and the one-file report for finding faults.
 *
 * The log lives in memory. It goes to the card, to LOG1.TXT and LOG2.TXT in
 * turn, only at moments that matter: after a start, while developing, when
 * something failed. Each file begins with the number of the save, so that
 * the newer one can be told. What was in them when the camera was switched
 * on, the end of the time before, goes to LOGOLD.TXT before it is written
 * over: if something went wrong, it is in there.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define LOG_SIZE 12288

#define HEAD 16                         /* "save 123" and spaces           */
#define OLD DIR "/LOGOLD.TXT"

static char file[HEAD + LOG_SIZE + 256];
#define text (file + HEAD)
static int used, unsaved;
static int number, times;               /* of the last save; saves since switching on */
static struct semaphore *mine;

/* One line, with the time since switching on in front. */
void note(const char *f, ...)
{
    uint32_t t = now(); int n;
    if (!mine) mine = create_named_semaphore("FbLog", 1);
    take_semaphore(mine, 0);
    if (used > LOG_SIZE - 200) {        /* the older half goes */
        int from = used / 2;
        while (from < used && text[from] != '\n') from++;
        memmove(text, text + from + 1, (size_t)(used - from - 1));
        used -= from + 1;
    }
    n = used + put(text + used, 16, "%4d.%02d  ", (int)(t / 1000), (int)(t % 1000 / 10));
    {
        va_list ap;
        va_start(ap, f);
        n += put_list(text + n, 180, f, ap);
        va_end(ap);
    }
    text[n++] = '\r'; text[n++] = '\n';
    used = n; unsaved = 1;
    give_semaphore(mine);
}

static const char *log_file(int n) { return n & 1 ? DIR "/LOG1.TXT" : DIR "/LOG2.TXT"; }

void log_save(void)
{
    int k, n, i;
    if (!unsaved || going_off) return;
    unsaved = 0;
    if (!times) for (k = 1; k <= 2; k++) {      /* go on counting where the last time ended */
        char b[HEAD];
        if (!card_peek(log_file(k), b, HEAD) || memcmp(b, "save ", 5)) continue;
        for (n = 0, i = 5; i < HEAD && b[i] >= '0' && b[i] <= '9'; i++) n = n * 10 + b[i] - '0';
        if ((n & 1) == (k & 1) && n > number) number = n;
    }
    if (times == 1) card_copy(log_file(number + 1), OLD);
    number = number < 99999999 ? number + 1 : 1; times++;
    put(file, HEAD, "save %d              ", number);
    file[HEAD - 2] = '\r'; file[HEAD - 1] = '\n';
    card_write(log_file(number), file, (uint32_t)(HEAD + used));
}

/* ----------------------------------------------------------- the report */

#define CP15(op) ({ unsigned v; __asm__ volatile ("mrc p15, 0, %0, " op : "=r"(v)); v; })

/* Written where the darkroom's picture usually is: the lab does one thing
 * at a time. */
#define page ((char *)proof)
#define ROOM (PROOF_W * PROOF_H * 3 / 2)
static int at;

static void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *f, ...)
{
    va_list ap;
    va_start(ap, f);
    if (at < ROOM - 2 * LOG_SIZE - 1600) at += put_list(page + at, 190, f, ap);
    va_end(ap);
    page[at++] = '\r'; page[at++] = '\n';
}

/* How long a known loop takes, to find the processor's clock. */
static int mhz(void)
{
    uint32_t t, n = 4000000, k = n;
    t = tickGet(); while (tickGet() == t) { }
    t = tickGet();
    __asm__ volatile ("1: subs %0, %0, #1\n nop\n nop\n nop\n nop\n bne 1b" : "+r"(k) : : "cc");
    t = tickGet() - t;                  /* eight cycles a round, a tick is 10 ms */
    return t ? (int)(n / 1000 * 8 / (t * 10)) : 0;
}

static int speed_of(int what)
{
    /* memory, in MB/s: 0 writing, 1 reading, 2 reading past the cache */
    uint32_t size = 262144, rounds = what == 2 ? 4 : 12, t, i, k, x = 0; uint32_t *m = AllocateMemory(size + 32);
    if (!m) return 0;
    t = tickGet(); while (tickGet() == t) { }
    t = tickGet();
    for (k = 0; k < rounds; k++) {
        volatile uint32_t *p = what == 2 ? (volatile uint32_t *)((uint32_t)m | UNCACHED) : m;
        if (what == 0) memset(m, 0, size);
        else for (i = 0; i < size / 4; i += 8) { x += p[i]; x += p[i + 1]; x += p[i + 2]; x += p[i + 3]; x += p[i + 4]; x += p[i + 5]; x += p[i + 6]; x += p[i + 7]; }
    }
    t = tickGet() - t;
    FreeMemory(m);
    (void)x;
    return t ? (int)(size / 1024 * rounds * 100 / t / 1024) : 0;
}

void report_save(void)
{
    static const char *const how[] = { "as usual", "after a start that failed", "with the previous version" };
    uint32_t all = 0, left = 0; int i; roll r;
    while (times < 2 && !going_off) { unsaved = 1; log_save(); }   /* the time before is in LOGOLD.TXT now */
    at = 0;
    say("Filmback %s for the EOS 5D", VERSION);
    say("%s", "");
    say("SUMMARY");
    say("  started %s; starter version %d; %d s ago", how[MIN(boot->how, 2)], (int)boot->version, (int)(now() / 1000));
    if (boot->how) say("  LOOK HERE: the start before this one did not finish");
    if (!intact()) say("  LOOK HERE: something has written over the program in memory. Switch off and on");
    if (!films) say("  LOOK HERE: no films in FILMBACK/FILMS");
    if (jpeg_only) say("  LOOK HERE: the last %d photos have no raw; the camera is set to JPEG", jpeg_only);
    if (lab.ended) say("  LOOK HERE: the last developing ended with: %s", fb_error(lab.ended));
    if (st.set.at_work && !lab_busy()) say("  LOOK HERE: the camera went off while a roll was being developed");
    for (i = 0; i < ROLLS; i++) if (st.r[i].number && st.r[i].failed)
        say("  LOOK HERE: roll %d: %d frames could not be developed", st.r[i].number, st.r[i].failed);
    if (st.set.fault) {
        uint32_t key; char name[9];
        memcpy(&key, st.set.fault_photo, 4);
        photo_name(key, name);
        say("  the last photo with a fault was %s: %s", name, fb_error(st.set.fault));
    }
    if (st.set.picture_went == PICTURE_FAILED) say("  a start with the start picture failed, so now it waits until Filmback opens");
    if (st.set.no_thumb) say("  prints have no thumbnail: with one, this camera cut them short");
    say("  %d raws on the card, %d films, %d frames waiting", photos, films, lab_waiting());
    if (roll_get(0, &r)) say("  loaded: roll %d, %s, %d of %d frames", r.number, r.film, r.frames, r.length);
    say("  last developing: %d prints, %d not, %d ms a frame", lab.prints, lab.failed, lab.ms);
    say("%s", "");
    say("ROLLS");
    for (i = 0; i < ROLLS; i++) if (st.r[i].number)
        say("  %d %s, %s, length %d, %d frames, %d prints, %d failed, %d s", st.r[i].number, st.r[i].film,
            st.r[i].is == ROLL_LOADED ? "loaded" : st.r[i].is == ROLL_WAITING ? "waiting" : "developed",
            st.r[i].length, st.r[i].frames, st.r[i].prints, st.r[i].failed, (int)st.r[i].seconds);
    say("%s", "");
    say("SETTINGS");
    say("  quality %d, wb %d, even %d, grain %d, glow %d, menu %d, beside %d, full %d, picture %d, awake %d, sheet %d, date %d, cut %d, layer %d %d, detail %d", st.set.quality,
        st.set.wb, st.set.even, !st.set.no_grain, !st.set.no_glow, st.set.menu_is_canon, st.set.beside, st.set.full, st.set.picture, st.set.awake, st.set.sheet, st.set.stamp, st.set.cut, st.set.layer, st.set.layer_went, st.set.detail);
    say("%s", "");
    say("CAMERA");
    GetMemoryInformation(&all, &left);
    say("  memory %d KB, free %d KB", (int)(all >> 10), (int)(left >> 10));
    say("  processor %x, caches %x, TCM %x, control %x", CP15("c0, c0, 0"), CP15("c0, c0, 1"), CP15("c0, c0, 2"), CP15("c1, c0, 0"));
    say("  cacheable %x %x, buffered %x, access %x %x", CP15("c2, c0, 0"), CP15("c2, c0, 1"), CP15("c3, c0, 0"), CP15("c5, c0, 2"), CP15("c5, c0, 3"));
    say("  regions %x %x %x %x %x %x %x %x", CP15("c6, c0, 0"), CP15("c6, c1, 0"), CP15("c6, c2, 0"), CP15("c6, c3, 0"),
        CP15("c6, c4, 0"), CP15("c6, c5, 0"), CP15("c6, c6, 0"), CP15("c6, c7, 0"));
    say("  about %d MHz; memory %d MB/s writing, %d reading, %d past the cache", mhz(), speed_of(0), speed_of(1), speed_of(2));
    say("%s", "");
    say("LOG");
    take_semaphore(mine, 0);
    memcpy(page + at, text, (size_t)used); at += used;
    give_semaphore(mine);
    say("%s", "");
    say("THE TIME BEFORE");
    i = card_read(OLD, page + at, LOG_SIZE + 512);
    if (i > 0) at += i; else say("  nothing");
    lab.result = card_write(DIR "/REPORT.TXT", page, (uint32_t)at) ? FB_OK : FB_E_WRITE;
    unsaved = 1; log_save();
}
