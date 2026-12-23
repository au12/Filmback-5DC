/*
 * report.c - the log, and the one-file report for finding faults.
 *
 * The log lives in memory. It goes to the card, to LOG1.TXT and LOG2.TXT in
 * turn, only at moments that matter: after a start, while developing, when
 * something failed, and with "detailed log" on every few seconds.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define LOG_SIZE 12288

static char text[LOG_SIZE + 256];
static int used, saves, unsaved;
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

void log_save(void)
{
    if (!unsaved || going_off) return;
    unsaved = 0;
    saves++;
    card_write(saves & 1 ? DIR "/LOG1.TXT" : DIR "/LOG2.TXT", text, (uint32_t)used);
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
    if (at < ROOM - LOG_SIZE - 600) at += put_list(page + at, 190, f, ap);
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
    at = 0;
    say("Filmback %s for the EOS 5D", VERSION);
    say("%s", "");
    say("SUMMARY");
    say("  started %s; starter version %d; %d s ago", how[MIN(boot->how, 2)], (int)boot->version, (int)(now() / 1000));
    if (boot->how) say("  LOOK HERE: the start before this one did not finish");
    if (!films) say("  LOOK HERE: no films in FILMBACK/FILMS");
    if (jpeg_only) say("  LOOK HERE: %d photos on this roll have no raw; the camera is set to JPEG", jpeg_only);
    if (lab.ended) say("  LOOK HERE: the last developing ended with: %s", fb_error(lab.ended));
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
    say("  quality %d, wb %d, even %d, grain %d, glow %d, menu %d, beside %d, blink %d, detail %d", st.set.quality, st.set.wb,
        st.set.even, !st.set.no_grain, !st.set.no_glow, st.set.menu_is_canon, st.set.beside, !st.set.no_blink, st.set.detail);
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
    lab.result = card_write(DIR "/REPORT.TXT", page, (uint32_t)at) ? FB_OK : FB_E_WRITE;
    unsaved = 1; log_save();
}
