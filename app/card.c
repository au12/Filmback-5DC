/*
 * card.c - files on the memory card.
 *
 * Canon's file functions have habits that everything here is built around:
 *
 *   - a read can come back short, or empty, while the card is busy: ask again
 *   - data arrives in memory behind the processor's cache: read it past the
 *     cache, or make the cache forget that memory first
 *   - a write can return before the last bytes have left the buffer: don't
 *     touch a buffer until the next call to Canon has come back
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define PIECE 8192

static uint8_t bounce[2 * PIECE] __attribute__((aligned(32)));
static struct semaphore *mine;          /* one small file at a time       */

/* One half of it or the other, as Canon and the card see it. */
static uint8_t *half(int n) { return (uint8_t *)((uint32_t)(bounce + (n & 1) * PIECE) | UNCACHED); }

/* The card has done something. The starter waits for as long as it does. */
static void moving(void) { boot->pulse++; }

/* Reads n bytes at off. to: whole cache lines, read past the cache. */
static int read_at(int h, uint32_t off, void *to, uint32_t n)
{
    uint32_t have = 0; int idle = 0;
    while (have < n) {
        int got;
        if (going_off || FIO_SeekFile(h, (int32_t)(off + have), 0) < 0) return -1;
        got = FIO_ReadFile(h, (uint8_t *)to + have, n - have);
        if (got < 0 || (uint32_t)got > n - have) return -1;
        have += (uint32_t)got;
        if (got) { idle = 0; moving(); continue; }
        if (++idle > 50) return (int)have;  /* that is all there is */
        msleep(4 + idle);
    }
    return (int)have;
}

int card_size(const char *path)
{
    /* What the function returns has not been seen written down anywhere, so
     * only the size it fills in counts. */
    uint32_t n = ~0u;
    if (going_off) return -1;
    FIO_GetFileSize(path, &n);
    moving();
    return n > 0x7FFFFFFF ? -1 : (int)n;
}

int card_read(const char *path, void *to, uint32_t room)
{
    int n = card_size(path), h, ok = 1; uint32_t at, k; uint8_t *b = half(0);
    if (n < 0 || (uint32_t)n > room) return -1;
    h = FIO_OpenFile(path, 0);
    if (h == -1) return -1;
    take_semaphore(mine, 0);
    for (at = 0; at < (uint32_t)n && ok; at += k) {
        k = MIN((uint32_t)n - at, PIECE);
        ok = read_at(h, at, b, k) == (int)k;
        if (ok) memcpy((uint8_t *)to + at, b, k);
    }
    give_semaphore(mine);
    FIO_CloseFile(h);
    return ok ? n : -1;
}

int card_peek(const char *path, void *to, uint32_t n)
{
    uint8_t *b = half(0); int h, ok;
    if (card_size(path) < (int)n || n > PIECE) return 0;
    h = FIO_OpenFile(path, 0);
    if (h == -1) return 0;
    take_semaphore(mine, 0);
    ok = read_at(h, 0, b, n) == (int)n;
    if (ok) memcpy(to, b, n);
    give_semaphore(mine);
    FIO_CloseFile(h);
    return ok;
}

int card_write(const char *path, const void *p, uint32_t n)
{
    int h, ok = 1, turn = 0; uint32_t at, k;
    if (going_off) return 0;
    h = FIO_CreateFile(path);
    if (h == -1) return 0;
    take_semaphore(mine, 0);
    for (at = 0; at < n && ok; at += k) {
        uint8_t *b = half(turn++);
        k = MIN(n - at, PIECE);
        memcpy(b, (const uint8_t *)p + at, k);
        ok = FIO_WriteFile(h, b, k) == (int)k;
        moving();
    }
    FIO_CloseFile(h);
    give_semaphore(mine);
    return ok;
}

int card_copy(const char *from, const char *to)
{
    int n = card_size(from), h, g, ok = 1, turn = 0, at, k;
    if (n <= 0) return 0;
    h = FIO_OpenFile(from, 0);
    if (h == -1) return 0;
    g = FIO_CreateFile(to);
    if (g != -1) {
        take_semaphore(mine, 0);
        for (at = 0; at < n && ok; at += k) {
            uint8_t *b = half(turn++);
            k = MIN(n - at, PIECE);
            ok = read_at(h, (uint32_t)at, b, (uint32_t)k) == k && FIO_WriteFile(g, b, (uint32_t)k) == k;
        }
        FIO_CloseFile(g);
        give_semaphore(mine);
    }
    FIO_CloseFile(h);
    return g != -1 && ok;
}

int card_list(const char *folder, card_each fn, void *ctx)
{
    /* Canon's own is 48 bytes or so; the rest is for names it didn't expect */
    static union { struct fio_file f; uint8_t room[512]; } e;
    void *d; int n = 0;
    if (going_off) return -1;
    d = FIO_FindFirstEx(folder, &e.f);
    if ((uint32_t)d < 0x10000) {        /* with the last slash, or without? */
        char bare[64]; int k = len(folder);
        copy(bare, folder, sizeof bare);
        if (k < 2 || k >= (int)sizeof bare || bare[k - 1] != '/') return -1;
        bare[k - 1] = 0;
        d = FIO_FindFirstEx(bare, &e.f);
        if ((uint32_t)d < 0x10000) return -1;
    }
    do {
        n++; moving();
        e.room[511] = 0;
        if (!fn(ctx, &e.f)) break;
    } while (!going_off && !FIO_FindNextEx(d, &e.f));
    FIO_FindClose(d);
    return n;
}

/* Looks first, as Magic Lantern does. Nobody has written down what Canon
 * thinks of making a folder that is there. */
void card_folder(const char *path)
{
    static union { struct fio_file f; uint8_t room[512]; } e;
    void *d;
    if (going_off) return;
    d = FIO_FindFirstEx(path, &e.f);
    if ((uint32_t)d < 0x10000) FIO_CreateDirectory(path); else FIO_FindClose(d);
    moving();
}

/* ------------------------------------------------- the engine's transfers */

typedef struct { card_files *f; fb_job *j; } order;

static struct msg_queue *orders;
static struct semaphore *moved;
static order slot[8];
static int next_slot;

/* The two halves of a raw are read side by side, each through a handle of
 * its own, so that neither has to look for its place again. */
static void carry_out(card_files *f, fb_job *j)
{
    uint8_t *b = (uint8_t *)((uint32_t)j->buf | UNCACHED);
    if (going_off) { j->got = -1; return; }
    if (j->file == FB_FILE_RAW) {
        static int last;
        int k = f->at[0] == j->off ? 0 : f->at[1] == j->off ? 1 : last ^ 1;
        last = k;
        j->got = read_at(f->raw[f->raw[1] == -1 ? 0 : k], j->off, b, j->len);
        if (j->got > 0) f->at[k] = j->off + (uint32_t)j->got;
    } else {
        if (f->out_at != (int)j->off && FIO_SeekFile(f->print, (int32_t)j->off, 0) < 0) { j->got = -1; return; }
        j->got = FIO_WriteFile(f->print, b, j->len);
        f->out_at = j->got == (int)j->len ? (int)(j->off + j->len) : -1;
    }
    if (j->got > 0) f->moved += (uint32_t)j->got;
}

static void card_task(void) __attribute__((used));
TASK(card_task)
static void card_task(void)
{
    for (;;) {
        order *o = NULL;
        msg_queue_receive(orders, &o, 0);
        if (!o) continue;
        carry_out(o->f, o->j);
        o->j->busy = 0;
        give_semaphore(moved);
    }
}

void card_io_start(void *files, fb_job *j)
{
    order *o = &slot[next_slot++ & 7];
    if (j->write) cache_clean(j->buf, j->len);
    j->busy = 1; j->got = -1;
    o->f = files; o->j = j;
    msg_queue_post(orders, (uint32_t)o);
}

void card_io_finish(void *files, fb_job *j)
{
    uint32_t t;
    if (!j->busy) return;
    t = now();
    while (j->busy) take_semaphore(moved, 100);
    ((card_files *)files)->waited += now() - t;
}

void card_io_fresh(void *files, void *buf, uint32_t n) { (void)files; cache_forget(buf, n); }

int card_open(card_files *f, const char *raw, const char *print)
{
    f->raw[0] = f->raw[1] = f->print = -1; f->at[0] = f->at[1] = 0; f->out_at = 0; f->waited = f->moved = 0;
    if (going_off) return 0;
    f->raw[0] = FIO_OpenFile(raw, 0);
    if (f->raw[0] == -1) return 0;
    f->raw[1] = FIO_OpenFile(raw, 0);   /* if it won't open twice, one has to do */
    if (!print) return 1;
    f->print = FIO_CreateFile(print);
    return f->print != -1;
}

void card_close(card_files *f)
{
    if (f->raw[0] != -1) FIO_CloseFile(f->raw[0]);
    if (f->raw[1] != -1) FIO_CloseFile(f->raw[1]);
    if (f->print != -1) FIO_CloseFile(f->print);
}

void card_start(void)
{
    mine = create_named_semaphore("FbSmall", 1);
    moved = create_named_semaphore("FbMoved", 0);
    orders = msg_queue_create("FbOrders", 8);
    /* the starter cleared this through the cache; the card writes behind it */
    cache_drop(bounce, sizeof bounce);
    task_create("FilmbackCard", 0x1C, STACK, card_task_begins, 0);
}
