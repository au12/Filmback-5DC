/*
 * lab.c - develops rolls, and everything else that takes a while.
 *
 * Runs below everything of Canon's, so the camera comes first at any time.
 * When the screen is taken away - a half-press of the shutter button does
 * that - the lab steps aside in the middle of a frame, and goes on there
 * when Filmback is opened again.
 *
 * A raw is only ever read. After each print the roll's progress is saved,
 * so a dead battery costs one frame's work.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

lab_view lab;
int lab_roll;
uint8_t proof[PROOF_W * PROOF_H * 3 / 2] __attribute__((aligned(4)));
volatile int proof_rows;

static struct semaphore *bell;
static volatile uint32_t asked;         /* a bit for each LAB_...         */

static struct { void *block[FB_M_PARTS + 2]; fb_work work; fb_tables *tables; uint8_t *large; } bench;
static char baked[FILE_NAME];                 /* which film is in the tables    */
static card_files files;
static fb_result result;
static uint32_t held_ms;

/* ------------------------------------------------------------- memory */

static void bench_free(void)
{
    int i;
    for (i = 0; i < COUNT(bench.block); i++) if (bench.block[i]) { FreeMemory(bench.block[i]); bench.block[i] = NULL; }
    bench.large = NULL;
    baked[0] = 0;
}

/* Whole cache lines. block: what to give back. */
static void *memory(uint32_t n, void **block)
{
    uint32_t a;
    *block = AllocateMemory(n + 64);
    if (!*block) { note("no memory for %d bytes", (int)n); return NULL; }
    a = ((uint32_t)*block + 31) & ~31u;
    /* whoever had it before may have left things in the cache */
    cache_drop((void *)a, (n + 31) & ~31u);
    return (void *)a;
}

static int bench_make(void)
{
    int i;
    for (i = 0; i <= FB_M_PARTS; i++) {
        void *a = memory(i < FB_M_PARTS ? fb_need(i) : sizeof(fb_tables), &bench.block[i]);
        if (!a) { bench_free(); return 0; }
        if (i < FB_M_PARTS) bench.work.part[i] = a; else bench.tables = a;
    }
    bench.work.uncached = UNCACHED;
    return 1;
}

/* ------------------------------------------------------- staying awake */

/* The camera would switch itself off in the middle. Canon's own firmware has
 * the same trouble when it erases photos, and does this around it: 2, and 1
 * when it is done. Nothing is stored in the camera. */
static void stay_awake(int yes)
{
    static int does; uint32_t v = yes ? 2 : 1;
    if (yes == does || (yes && !st.set.awake) || going_off) return;
    does = yes;
    prop_request_change(PROP_AUTO_OFF, &v, 4);
}

/* ----------------------------------------------------------- one frame */

static void describe(const fb_raw *r)
{
    int n = 0, room = sizeof lab.exposure; char *o = lab.exposure;
    if (r->exp_n && r->exp_d) {
        if (r->exp_n >= r->exp_d) n += put(o + n, room - n, "%d s ", (int)(r->exp_n / r->exp_d));
        else n += put(o + n, room - n, "1/%d ", (int)((r->exp_d + r->exp_n / 2) / r->exp_n));
    }
    if (r->fnum_n && r->fnum_d) {
        int f = (int)((r->fnum_n * 10 + r->fnum_d / 2) / r->fnum_d);
        n += f >= 100 || f % 10 == 0 ? put(o + n, room - n, "f/%d", f / 10) : put(o + n, room - n, "f/%d.%d", f / 10, f % 10);
    }
    if (r->iso) put(o + n, room - n, "\nISO %d", r->iso);
}

static int tick(void *ctx, int done, int total)
{
    (void)ctx;
    if (!lab.exposure[0] && result.stage >= 1) describe(&result.raw);
    lab.row = done; lab.rows = total; lab.news++;
    if (lab.hold) {
        uint32_t t = now();
        stay_awake(0);                  /* it waits for somebody: the camera may sleep */
        while (lab.hold && !lab.stop && !going_off) msleep(100);
        stay_awake(1);
        held_ms += now() - t;
    }
    return lab.stop || going_off;
}

/* Did Filmback make this file? The camera's own JPEG is never replaced. */
static int ours(const char *path)
{
    static char b[1024]; int i;
    if (!card_peek(path, b, sizeof b)) return card_size(path) < 1024;
    for (i = 0; i < (int)sizeof b - 8; i++) if (!memcmp(b + i, "Filmback", 8)) return 1;
    return 0;
}

static void make_folder(const roll *r)
{
    char path[24];
    put(path, sizeof path, "A:/DCIM/ROLL%04d", r->number);
    card_folder(path);
}

/* Is the whole print on the card? Its thumbnail goes into the top of the file
 * when the rest is done, and nobody has written down whether a 5D keeps the
 * rest of a file then. 1: yes. 0: it has another size. -1: there is none. */
static int complete(const char *print)
{
    int i, n = -1;
    for (i = 0; i < 10 && !going_off; i++) {
        n = card_size(print);
        if (n == (int)result.bytes) return 1;
        msleep(50);
    }
    if (going_off) return 1;            /* no telling any more: it isn't the thumbnail's fault */
    note("%s: %d bytes on the card, %d written", lab.name, n, (int)result.bytes);
    return n < 0 ? -1 : 0;
}

static int frame(const roll *r, uint32_t key, int number)
{
    char raw[40], print[40], words[48], maker[20]; fb_opts o; fb_io io; int rc, i;
    photo_path(key, raw);
    print_path(r, key, st.set.beside, print);
    if (st.set.beside && card_size(print) >= 0 && !ours(print)) { make_folder(r); print_path(r, key, 0, print); }

    /* a photo just taken may still be on its way to the card: wait until it
     * has stopped growing */
    if (key == photo[photos - 1] && now() - last_photo < 30000) {
        int size = card_size(raw), before = -2;
        for (i = 0; i < 40 && (size != before || size < 300000) && !lab.stop && !going_off; i++) { msleep(300); before = size; size = card_size(raw); }
    }

    memset(&o, 0, sizeof o);
    marks_load();
    o.ev = (int16_t)((r->push + (st.set.sheet ? mark_ev(key) : 0)) * 100 / 3);
    o.quality = st.set.quality ? 84 : 92;
    o.wb = st.set.wb;
    o.auto_ev = st.set.even;
    o.no_grain = st.set.no_grain; o.no_glow = st.set.no_glow; o.stamp = st.set.stamp;
    o.seed = key;
    put(maker, sizeof maker, "Filmback %s", VERSION);
    put(words, sizeof words, "Roll %d, frame %d, %s", r->number, number, lab.film);
    o.software = maker; o.note = words;
    o.proof = proof; o.proof_w = PROOF_W; o.proof_h = PROOF_H; o.proof_rows = &proof_rows;
    o.large = bench.large; o.large_w = VIEW_W; o.large_h = VIEW_H;
    io.ctx = &files; io.start = card_io_start; io.finish = card_io_finish; io.fresh = card_io_fresh; io.tick = tick;

    for (i = 0; i < 2; i++) {           /* a read that fails gets a second chance */
        proof_rows = 0; lab.picture++; lab.row = 0; lab.exposure[0] = 0; lab.news++;
        o.no_thumb = st.set.no_thumb;
        rc = card_open(&files, raw, print) ? fb_develop(&bench.work, &io, bench.tables, &o, &result)
           : files.raw[0] == -1 ? FB_E_READ : FB_E_WRITE;
        card_close(&files);
        if (rc == FB_OK || rc == FB_E_DAMAGED) {
            int all = complete(print);
            if (all < 0) rc = FB_E_WRITE;
            if (!all && !st.set.no_thumb) {     /* again without, and so are all that follow */
                st.set.no_thumb = 1; i = -1;
                continue;
            }
        }
        if (rc != FB_E_READ || lab.stop || going_off) break;
        msleep(500);
    }
    if (rc && rc != FB_E_DAMAGED && files.print != -1 && !going_off) FIO_RemoveFile(print);
    if (rc == FB_OK || rc == FB_E_DAMAGED) {        /* so that the camera can show it again */
        char small[48];
        proof_path(r, key, small);
        if (bench.large) card_write(small, bench.large, VIEW_SIZE); else card_write(small, proof, sizeof proof);
    }
    return going_off && rc ? FB_STOPPED : rc;
}

/* -------------------------------------------------------- whole rolls */

int lab_busy(void) { return lab.doing == LAB_DEVELOP; }

int lab_waiting(void)
{
    int i, n = 0;
    for (i = 0; i < ROLLS; i++) {
        const roll *r = &st.r[i];
        if (r->number && r->is != ROLL_DONE) n += MAX(r->frames - r->prints - r->failed, 0);
    }
    return n;
}

/* As it comes from Canon, a 5D switches itself off after a minute, and a frame
 * takes 18 seconds. Once a camera has stayed on for so many frames, or is told
 * to stay awake, there is nothing to say; until it falls asleep over them. */
int lab_may_sleep(void)
{
    int n = lab_waiting() + new_photos;
    return n >= 3 && (st.set.at_work || (!st.set.awake && n > st.set.stayed));
}

/* A full roll, and nobody there. Not with the contact sheet, which is for
 * looking at. And not when it has been cut off twice already: then the camera
 * falls asleep over it, and somebody has to see to that. */
int lab_by_itself(void)
{
    return st.set.full == FULL_DEVELOPS && !st.set.sheet && (st.set.cut < 2 || st.set.awake);
}

/* Left out on the contact sheet. */
static int left_out(uint32_t key) { return st.set.sheet && mark_out(key); }

static int all_left_out(void)
{
    int i, k, n = 0;
    for (i = 0; i < ROLLS; i++) {
        const roll *r = &st.r[i];
        if (r->number && r->is == ROLL_WAITING) for (k = photo_after(MAX(r->from, r->done)); k < photos && photo[k] <= r->to; k++) n += left_out(photo[k]);
    }
    return n;
}

/* The oldest roll that waits. */
static int next_roll(roll *r)
{
    int i;
    for (i = ROLLS - 1; i >= 0; i--)
        if (st.r[i].number && st.r[i].is == ROLL_WAITING) return roll_get(st.r[i].number, r);
    return 0;
}

/* Its film, in the tables. */
static int film_ready(const char *file, fb_film *f)
{
    int line = 0, rc = film_read(file, f, &line); uint32_t t = now();
    if (rc) { note("%s: %s, line %d", file, fb_error(rc), line); return rc; }
    if (same(baked, file)) return FB_OK;
    baked[0] = 0;
    if ((rc = fb_film_bake(f, fb_matrix_5d, bench.tables)) != FB_OK) return rc;
    copy(baked, file, sizeof baked);
    note("%s baked in %d ms", file, (int)(now() - t));
    return FB_OK;
}

static int one_roll(roll *r)
{
    static fb_film f; char path[40]; int i, rc, n = 0, first = photo_after(r->from); uint32_t t;
    lab.roll = r->number; lab.frames = r->frames; lab.news++;
    if ((rc = film_ready(r->film, &f)) != FB_OK) {
        put(lab.text, sizeof lab.text, "Roll %d: its film %s isn" S_QUOTE "t on the card", r->number, r->film);
        return FB_E_RECIPE;
    }
    copy(lab.film, f.name, sizeof lab.film);
    memcpy(lab.accent, f.accent, 3); lab.label = f.label;
    if (!st.set.beside) make_folder(r);
    card_folder(DIR "/PROOFS");
    put(path, sizeof path, DIR "/PROOFS/ROLL%04d", r->number);
    card_folder(path);

    for (i = first; i < photos && photo[i] <= r->to; i++) {
        uint32_t key = photo[i], took;
        if (key <= r->done) continue;
        if (left_out(key)) {
            r->failed++; r->done = key;
            if (i + 1 == photos || photo[i + 1] > r->to) r->is = ROLL_DONE;
            roll_put(r);
            continue;
        }
        lab.frame = i - first + 1;
        photo_name(key, lab.name);
        held_ms = 0; t = now();
        rc = frame(r, key, lab.frame);
        took = now() - t - held_ms;
        if (rc == FB_STOPPED || rc == FB_E_WRITE || rc == FB_E_MEMORY) return rc;
        if (rc && rc != FB_E_DAMAGED) { r->failed++; lab.failed++; }
        else {
            r->prints++; lab.prints++; n++;
            if (rc) lab.failed++;
            lab.ms = n == 1 && !lab.ms ? (int)took : (lab.ms * 3 + (int)took) / 4;
        }
        if (rc) {
            note("%s: %s", lab.name, fb_error(rc));
            st.set.fault = (uint8_t)rc; memcpy(st.set.fault_photo, &key, 4);
        }
        r->done = key; r->seconds += took / 1000;
        if (i + 1 == photos || photo[i + 1] > r->to) r->is = ROLL_DONE;
        roll_put(r);
        state_save();
        lab.total_done++; lab.news++;
        note("%s roll %d: %d ms, card %d ms, %d KB, check %x", lab.name, r->number, (int)took, (int)files.waited,
             (int)(result.bytes >> 10), (int)result.check);
        log_save();                     /* the camera may be off before the next one */
    }
    r->is = ROLL_DONE;                  /* also when nothing was left to do */
    roll_put(r); state_save();
    return FB_OK;
}

static void develop(void)
{
    roll r; int rc = FB_OK;
    lab.prints = lab.failed = lab.total_done = lab.ms = 0; lab.text[0] = 0; lab.stop = 0;
    rolls_look();
    if (roll_get(0, &r) && r.frames) {  /* the one in the camera is rewound */
        r.is = ROLL_WAITING; r.to = photo[photos - 1];
        roll_put(&r); state_save();
    }
    marks_load();
    lab.total = lab_waiting() - all_left_out();
    lab.ended = FB_OK;
    if (!next_roll(&r)) { st.set.at_work = 0; return; }
    note("developing %d frames", lab.total);
    if (!intact()) { lab.result = lab.ended = FB_E_MEMORY; return; }
    if (!bench_make()) { lab.result = lab.ended = FB_E_MEMORY; return; }
    bench.large = memory(VIEW_SIZE, &bench.block[FB_M_PARTS + 1]);      /* without it, the smaller one does */
    if (st.set.at_work) { st.set.stayed = 0; st.set.cut = (uint8_t)MIN(st.set.cut + 1, 9); }      /* it fell asleep the last time */
    st.set.at_work = 1;
    state_save();
    stay_awake(1);
    while (rc == FB_OK && next_roll(&r)) rc = one_roll(&r);
    stay_awake(0);
    bench_free();
    if (!going_off) {
        int n = MIN(lab.total_done, 255);
        st.set.at_work = 0;
        if (rc == FB_OK) st.set.cut = 0;
        if (rc == FB_OK && n > st.set.stayed) st.set.stayed = (uint8_t)n;
        state_save();
    }
    lab.result = lab.ended = rc;
    note("developing ended: %s; %d prints, %d not", fb_error(rc), lab.prints, lab.failed);
    log_save();
}

/* -------------------------------------- a photo over the whole screen */

big_view big;
static void *view_block;

static int view_memory(void)
{
    big.made = 0;
    big.v = memory(sizeof(viewer), &view_block);
    big.failed = !big.v;
    return big.v != NULL;
}

/* First nobody can see it any more, then it goes. */
static void view_free(void)
{
    void *b = view_block;
    big.made = 0; big.v = NULL; view_block = NULL;
    if (b) FreeMemory(b);
    layer_free();
}

/* What a raw will look like, from the little picture inside it. */
static int look(const roll *r, uint32_t key, int w, int h, int planar, uint8_t *yuv)
{
    char path[40]; fb_opts o; fb_io io; fb_raw raw; int rc;
    photo_path(key, path);
    memset(&o, 0, sizeof o);
    o.ev = (int16_t)((r->push + mark_ev(key)) * 100 / 3); o.wb = st.set.wb; o.auto_ev = st.set.even;
    io.ctx = &files; io.start = card_io_start; io.finish = card_io_finish; io.fresh = card_io_fresh; io.tick = NULL;
    rc = card_open(&files, path, NULL) ? fb_look(&bench.work, &io, bench.tables, &o, &raw, w, h, planar, yuv) : FB_E_READ;
    card_close(&files);
    return rc;
}

/* The picture that is wanted. raw 0: of a print, from its small copy on the
 * card; those from before 0.5.0 are smaller. 1: of a raw. -1: its film is gone. */
static void view_wanted(const roll *r, int raw)
{
    uint32_t wish = big.wish, key = big.key, t = now(); viewer *v = big.v; int w = VIEW_W, h = VIEW_H, none, i;
    if (raw < 0) none = 1;
    else if (raw) none = look(r, key, w, h, 1, v->yuv);
    else {
        char path[48]; int n;
        proof_path(r, key, path);
        n = card_read(path, v->yuv, VIEW_SIZE);
        if (n == PROOF_W * PROOF_H * 3 / 2) { w = PROOF_W; h = PROOF_H; }
        none = n != w * h * 3 / 2;
    }
    big.made = 0;                       /* the screen can't have it while it changes */
    if (!none) {
        big.full = layer_wanted() && layer_memory();
        if (big.full) layer_make(v, w, h); else view_make(v, w, h);
    }
    big.none = none; big.of = key; big.made = wish; lab.news++;
    if (st.set.detail) note("a large picture took %d ms", (int)(now() - t));
    /* somebody who turns the dial fast sees some of them, too */
    for (i = 0; i < 10 && big.shown != wish; i++) msleep(10);
}

/* Leafing through a developed roll. */
static void view_prints(void)
{
    int id = big.on; roll r;
    if (!id) return;
    if (!intact() || !roll_get(prints_of, &r)) big.failed = 1;
    else if (view_memory()) while (big.on == id && !lab.hold && !going_off) {
        if (big.made != big.wish) view_wanted(&r, 0); else take_semaphore(bell, 100);
    }
    lab.news++;
    view_free();
}

/* -------------------------------------------------- the contact sheet
 * Stays at it while the screen is open: draws the page that it shows, and
 * draws a frame again when it has been made lighter or darker. The memory is
 * given back when the screen closes, whatever closed it. */

sheet_view sheet;

static int thumb(const roll *r, uint32_t key, int slot)
{
    uint8_t *yuv = bench.work.part[FB_M_OUT]; int rc = look(r, key, THUMB_W, THUMB_H, 0, yuv);
    if (!rc) d_thumb_make(big.v->thumbs[slot], yuv);
    return rc;
}

static void sheet_make(void)
{
    static uint16_t list[ROLLS]; static fb_film f; roll r;
    int i, n = 0, id = sheet.on, step = -1, page = -1, film_is = FB_OK;
    if (!id) return;
    marks_load();
    rolls_look();
    for (i = ROLLS - 1; i >= 0; i--) if (st.r[i].number && ((st.r[i].is == ROLL_WAITING && !st.r[i].done) || (st.r[i].is == ROLL_LOADED && st.r[i].frames))) list[n++] = st.r[i].number;
    if (n && (!intact() || !bench_make())) n = 0;               /* developing will say so */
    if (n && !view_memory()) n = -2;                            /* it could develop, but nobody has seen the frames */
    sheet.rolls = n; lab.news++;
    while (n > 0 && sheet.on == id && !lab.hold && !going_off) {
        if (step != sheet.step) {
            step = MIN(sheet.step, n - 1);
            if (!roll_get(list[step], &r)) break;
            film_is = film_ready(r.film, &f);
            sheet.number = r.number; sheet.first = photo_after(r.from);
            for (i = sheet.first; i < photos && (r.is == ROLL_LOADED || photo[i] <= r.to); i++) { }
            sheet.count = i - sheet.first;
            copy(sheet.file, r.film, sizeof sheet.file);
            page = -1; sheet.made_page = -1; sheet.ready = step + 1; lab.news++;
        }
        if (big.on) {                   /* one of them, large, comes first */
            if (big.made != big.wish) view_wanted(&r, film_is ? -1 : 1); else take_semaphore(bell, 100);
            continue;
        }
        if (page != sheet.page) { page = sheet.page; sheet.made = sheet.bad = sheet.again = 0; sheet.made_page = page; }
        for (i = 0; i < SHEET && page * SHEET + i < sheet.count; i++) if (!((sheet.made & ~sheet.again) >> i & 1)) break;
        if (i == SHEET || page * SHEET + i >= sheet.count) { take_semaphore(bell, 100); continue; }
        cli_and(&sheet.again, ~(1u << i));
        if (film_is || thumb(&r, photo[sheet.first + page * SHEET + i], i)) sheet.bad |= 1u << i;
        sheet.made |= 1u << i; lab.news++;
    }
    view_free();
    bench_free();
}

/* --------------------------------------------------- deleting prints
 * Only files that Filmback made: the .JPG files in DCIM/ROLLnnnn and the
 * small copies. A raw never ends in .JPG and never lies in there. */

static int gather(void *ctx, const struct fio_file *f)
{
    char (*n)[13] = ctx; int k = len(f->name);
    if ((f->mode & 0x10) || k < 5 || k > 12 || (memcmp(f->name + k - 4, ".JPG", 4) && memcmp(f->name + k - 4, ".PRF", 4))) return 1;
    while ((*n)[0]) n++;
    copy(*n, f->name, 13);
    return n - (char (*)[13])ctx < 62;  /* so many at a time */
}

static void empty(const char *folder)
{
    static char names[64][13]; char path[64], last[13] = ""; int i;
    for (;;) {
        memset(names, 0, sizeof names);
        if (card_list(folder, gather, names) < 0 || !names[0][0] || going_off) return;
        if (same(last, names[0])) { note("%s%s stays", folder, last); return; }
        copy(last, names[0], 13);
        for (i = 0; names[i][0] && !going_off; i++) {
            put(path, sizeof path, "%s%s", folder, names[i]);
            FIO_RemoveFile(path);
            lab.row++; lab.news++;
        }
    }
}

static void delete_prints(void)
{
    int i; roll r; char path[48];
    lab.row = 0;
    for (i = 0; i < ROLLS && !going_off; i++) {
        if (!st.r[i].number || st.r[i].is != ROLL_DONE || (lab_roll && st.r[i].number != lab_roll)) continue;
        if (!roll_get(st.r[i].number, &r)) continue;
        put(path, sizeof path, "A:/DCIM/ROLL%04d/", r.number); empty(path);
        put(path, sizeof path, DIR "/PROOFS/ROLL%04d/", r.number); empty(path);
        if (going_off) break;
        r.prints = 0;
        roll_put(&r);
        note("the prints of roll %d are deleted", r.number);
    }
    state_save();
    lab.result = FB_OK;
}

/* ----------------------------------------------- the previous version
 * A version that has started well twice becomes PREVIOUS.BIN: what the
 * starter goes back to if a later one won't start, or is damaged. */
int kept(void)
{
    fb_main m;
    return card_peek(PREVIOUS_FILE, &m, sizeof m) && m.magic == MAIN_MAGIC && m.check == boot->main_check;
}

static void keep(void)
{
    if (boot->how != START_NORMAL) return;
    if (st.proven != boot->main_check) { st.proven = boot->main_check; state_save(); return; }
    if (kept()) return;
    note("kept as the previous version: %s", card_copy(MAIN_FILE, PREVIOUS_FILE) ? "yes" : "no");
}

/* ---------------------------------------------- a copy of Canon's ROM */

/* Reads it and writes a file; changes nothing. */
static void rom_copy(void)
{
    enum { PART = 65536, PARTS = 128 };
    uint8_t *m = AllocateMemory(PART + 64), *b; int h, i, ok = 1;
    lab.rows = PARTS; lab.row = 0; lab.result = FB_E_MEMORY; lab.stop = 0;
    if (!m) return;
    b = (uint8_t *)(((uint32_t)m + 31) & ~31u);
    cache_drop(b, PART);
    b = (uint8_t *)((uint32_t)b | UNCACHED);
    lab.result = FB_E_WRITE;
    h = FIO_CreateFile(DIR "/ROM1.BIN");
    if (h != -1) {
        for (i = 0; i < PARTS && ok && !going_off && !lab.stop; i++) {
            memcpy(b, (const void *)(0xFF800000u + (uint32_t)i * PART), PART);
            ok = FIO_WriteFile(h, b, PART) == PART;
            msleep(10);
            lab.row = i + 1; lab.news++;
        }
        FIO_CloseFile(h);
        lab.result = lab.stop || going_off ? FB_STOPPED : ok ? FB_OK : FB_E_WRITE;
        if (lab.result && !going_off) FIO_RemoveFile(DIR "/ROM1.BIN");
    }
    FreeMemory(m);
    note("copy of the ROM: %s", fb_error(lab.result));
}

/* ------------------------------------------------------------ the task */

static void lab_task(void) __attribute__((used));
TASK(lab_task)
static void lab_task(void)
{
    for (;;) {
        int what = 0;
        take_semaphore(bell, 0);
        while (asked && !going_off) {
            while (!(asked >> what & 1)) what++;
            cli_and(&asked, ~(1u << what));
            lab.doing = what; lab.news++;
            switch (what) {
            case LAB_FILMS:   films_load(); break;
            case LAB_LOOK:    rolls_look(); break;
            case LAB_DEVELOP: develop(); break;
            case LAB_REPORT:  report_save(); break;
            case LAB_ROM:     rom_copy(); break;
            case LAB_DELETE:  delete_prints(); break;
            case LAB_KEEP:    keep(); break;
            case LAB_SHEET:   sheet_make(); break;
            case LAB_VIEW:    view_prints(); break;
            }
            lab.doing = LAB_NONE; lab.news++;
            what = 0;
        }
    }
}

void lab_do(int what)
{
    cli_or(&asked, 1u << what);
    give_semaphore(bell);
}

void lab_wake(void) { give_semaphore(bell); }

void lab_start(void)
{
    bell = create_named_semaphore("FbLab", 0);
    task_create("FilmbackLab", 0x1F, STACK, lab_task_begins, 0);
}
