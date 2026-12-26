/*
 * canon.c - the parts of Canon's firmware 1.1.1 that a program on the card
 * can see, acted out. The addresses are Canon's; the code is ours.
 *
 * Where the real behavior is known it comes from two places: Magic
 * Lantern's 5D Classic port, and what Soup Engine's author measured on the
 * camera and wrote down. Where it isn't known, the harsher choice is made.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "vcam.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define RET_TASK   0xFFFFFF10u      /* a task's lr: returning ends it       */
#define RET_CALL   0xFFFFFF20u      /* a handler we called has returned     */
#define FOREVER    (~0ull)

#define R(i)       (v->c.r[i])
#define ARG(n)     ((n) < 4 ? R(n) : cpu_peek32(&v->c, R(13) + 4u * ((uint32_t)(n) - 4)))

/* Canon's variables that are read directly. */
#define A_DISPLAY_ON   0x0000FCA0u
#define A_BMP_READY    0x0000F3A8u
#define A_VRAM         0x00029328u
#define A_PB_PALETTE   0x00029380u
#define A_GUI_QUEUE    0x0001271Cu
#define A_GUI_SEM      0x00012720u
#define A_PLAY         0x000027D8u
#define A_PLAY_ERASE   0x00003D50u
#define A_MENU         0x00004C48u

#define VRAM_AT        0x0058919Cu
#define PHOTO_AT       0x01800000u      /* Canon's own photo; the place is made up */
#define A_PHOTO        0x00029634u
#define EVENTS_AT      0x00041000u
#define OBJS_AT        0x00042000u
#define PROPBUF_AT     0x00043000u

/* ------------------------------------------------------------- utility */

double vc_seconds(const vcam *v) { return (double)v->c.cyc / (double)VCAM_HZ; }

void vc_note(vcam *v, const char *fmt, ...)
{
    va_list ap;
    if (!v->log) return;
    fprintf(v->log, "[%9.3f] ", vc_seconds(v));
    va_start(ap, fmt); vfprintf(v->log, fmt, ap); va_end(ap);
    fputc('\n', v->log);
    fflush(v->log);
}

static uint32_t rnd(vcam *v)
{
    v->rng = v->rng * 1664525u + 1013904223u;
    return v->rng >> 8;
}

static void gets_cam(vcam *v, uint32_t a, char *d, size_t n)
{
    size_t i;
    for (i = 0; i + 1 < n; i++) {
        d[i] = (char)cpu_peek8(&v->c, a + (uint32_t)i);
        if (!d[i]) return;
    }
    d[i] = 0;
}

static void puts_cam(vcam *v, uint32_t a, const char *s)
{
    do cpu_poke8(&v->c, a++, (uint8_t)*s); while (*s++);
}

static void died(vcam *v, const char *fmt, ...)
{
    va_list ap;
    if (v->crashed) return;
    va_start(ap, fmt); vsnprintf(v->why, sizeof v->why, fmt, ap); va_end(ap);
    v->crashed = 1;
    vc_note(v, "CRASH: %s", v->why);
}

/* --------------------------------------------------------------- tasks */

static void ctx_save(vcam *v)
{
    vc_task *t;
    if (v->cur < 0) return;
    t = &v->t[v->cur];
    memcpy(t->r, v->c.r, sizeof t->r);
    t->cpsr = cpu_cpsr(&v->c);
}

static void ctx_load(vcam *v, int i)
{
    vc_task *t = &v->t[i];
    memcpy(v->c.r, t->r, sizeof t->r);
    cpu_set_cpsr(&v->c, t->cpsr);
    v->cur = i;
    v->c.may[0].n = v->c.may[1].n = 0;
    v->c.cyc += 250;                       /* a context switch */
    {
        int k; for (k = 0; k < 16; k++) v->c.ready[k] = v->c.cyc;
    }
}

static int task_new(vcam *v, const char *name, int prio, uint32_t stack,
                    uint32_t entry, uint32_t arg)
{
    static const uint32_t stacks_lo = 0x00100000, stacks_hi = 0x00180000;
    static uint32_t next;
    int i;
    if (next < stacks_lo) next = stacks_lo;
    for (i = 0; i < VC_MAX_TASKS; i++) if (v->t[i].state == T_FREE) break;
    if (i == VC_MAX_TASKS) return -1;
    memset(&v->t[i], 0, sizeof v->t[i]);
    stack = (stack + 63) & ~63u;
    if (next + stack > stacks_hi) next = stacks_lo;
    v->t[i].stack_lo = next; next += stack;
    v->t[i].stack_hi = next;
    v->t[i].state = T_READY;
    v->t[i].prio  = prio;
    v->t[i].id    = 0x100 + v->next_id++;
    v->t[i].wake  = FOREVER;
    snprintf(v->t[i].name, sizeof v->t[i].name, "%s", name);
    v->t[i].r[0]  = arg;
    v->t[i].r[13] = v->t[i].stack_hi - 20;   /* an odd word: nobody promises an even one */
    v->t[i].r[14] = RET_TASK;
    v->t[i].r[15] = entry;
    v->t[i].cpsr  = 0x13;
    v->t[i].stack_min = v->t[i].stack_hi;
    /* as VxWorks does, so that one can see later how far down it was used */
    { uint32_t a; for (a = v->t[i].stack_lo; a < v->t[i].stack_hi; a += 4) cpu_poke32(&v->c, a, 0xEEEEEEEEu); }
    return i;
}

int vc_stack_left(vcam *v, int task)
{
    uint32_t a = v->t[task].stack_lo;
    while (a < v->t[task].stack_hi && cpu_peek32(&v->c, a) == 0xEEEEEEEEu) a += 4;
    return (int)(a - v->t[task].stack_lo);
}

static int task_by_id(const vcam *v, uint32_t id)
{
    int i;
    for (i = 0; i < VC_MAX_TASKS; i++)
        if (v->t[i].state != T_FREE && (uint32_t)v->t[i].id == id) return i;
    return -1;
}

static vc_obj *obj_new(vcam *v, const char *name, int is_queue, int count)
{
    int i;
    for (i = 0; i < VC_MAX_OBJS; i++) if (!v->o[i].used) break;
    if (i == VC_MAX_OBJS) return NULL;
    memset(&v->o[i], 0, sizeof v->o[i]);
    v->o[i].used = 1; v->o[i].is_queue = is_queue; v->o[i].count = count;
    v->o[i].addr = OBJS_AT + (uint32_t)i * 0x40;
    snprintf(v->o[i].name, sizeof v->o[i].name, "%s", name);
    return &v->o[i];
}

static vc_obj *obj_at(vcam *v, uint32_t a)
{
    int i = (int)((a - OBJS_AT) / 0x40);
    if (a < OBJS_AT || i >= VC_MAX_OBJS || !v->o[i].used || v->o[i].addr != a) return NULL;
    return &v->o[i];
}

/* The fields a program looks at: a semaphore's state at +8, a queue's
 * length at +0x18. */
static void obj_sync(vcam *v, const vc_obj *o)
{
    cpu_poke32(&v->c, o->addr + (o->is_queue ? 0x18u : 8u), (uint32_t)o->count);
}

/* Give a waiting task what it waited for. Highest priority first. */
static void obj_wake(vcam *v, vc_obj *o)
{
    while (o->count > 0) {
        int i, best = -1;
        for (i = 0; i < VC_MAX_TASKS; i++) {
            vc_task *t = &v->t[i];
            if ((t->state == T_SEM || t->state == T_QUEUE) && t->obj == (int)(o - v->o)
                && (best < 0 || t->prio < v->t[best].prio)) best = i;
        }
        if (best < 0) break;
        o->count--;
        if (o->is_queue) {
            uint32_t m = o->msg[o->head];
            o->head = (o->head + 1) % VC_QLEN;
            if (v->t[best].out) cpu_poke32(&v->c, v->t[best].out, m);
        }
        v->t[best].state = T_READY;
        v->t[best].wake  = FOREVER;
        v->t[best].r[0]  = 0;
        if (best == v->cur) R(0) = 0;
    }
    obj_sync(v, o);
}

static void block(vcam *v, int state, uint64_t cycles)
{
    vc_task *t = &v->t[v->cur];
    v->c.r[15] = v->c.r[14];
    ctx_save(v);
    t->state = state;
    t->wake  = cycles == FOREVER ? FOREVER : v->c.cyc + cycles;
    v->cur   = -1;
}

static uint64_t ms_cycles(uint32_t ms)
{
    uint64_t ticks = (ms + 9) / 10;
    if (!ticks) ticks = 1;
    return ticks * VCAM_TICK;
}

/* ---------------------------------------------------------------- card */

static int map_path(vcam *v, const char *cam, char *out, size_t n)
{
    const char *p = cam;
    if (p[0] && p[1] == ':') { if (toupper((unsigned char)p[0]) != 'A') return -1; p += 2; }
    while (*p == '/') p++;
    snprintf(out, n, "%s", v->card);
    /* FAT doesn't mind the case of a name; this computer may */
    while (*p) {
        char part[256]; size_t k = 0;
        DIR *d; struct dirent *e; char hit[256] = "";
        while (*p && *p != '/' && k + 1 < sizeof part) part[k++] = *p++;
        part[k] = 0;
        while (*p == '/') p++;
        if (!part[0]) break;
        if ((d = opendir(out)) != NULL) {
            while ((e = readdir(d)) != NULL)
                if (!strcasecmp(e->d_name, part)) { snprintf(hit, sizeof hit, "%s", e->d_name); break; }
            closedir(d);
        }
        if (strlen(out) + strlen(part) + 2 > n) return -1;
        strcat(out, "/"); strcat(out, hit[0] ? hit : part);
    }
    return 0;
}

static int card_ok(vcam *v) { return v->card_in && v->c.cyc >= v->card_ready_at; }

static void settle(vcam *v, vc_file *f)
{
    if (f->lazy_n) {
        uint8_t *p = cpu_dma(&v->c, f->lazy_buf, f->lazy_n);
        if (p && f->f) {
            fseek(f->f, f->lazy_pos, SEEK_SET);
            fwrite(p, 1, f->lazy_n, f->f);
        }
        f->lazy_n = 0;
    }
}

static void settle_all(vcam *v)
{
    int i; for (i = 0; i < VC_MAX_FILES; i++) if (v->f[i].used) settle(v, &v->f[i]);
}

#define CARD_FROM 0.80
/* One use of the card. Returns 1 when the battery is pulled right here. */
static int card_op(vcam *v)
{
    /* Canon brings the card up in steps while the camera starts. 0.2.1 first
     * touched it at this point, and a real 5D took whole rolls with it. 0.3.0
     * did 0.3 seconds sooner, and photos never reached the card. */
    if (!v->card_ops && !v->dead && vc_seconds(v) < CARD_FROM) { died(v, "used the card %.2f s after the start, before the camera has it ready", vc_seconds(v)); return 1; }
    v->card_ops++;
    if (v->cut_at_op && v->card_ops >= v->cut_at_op) {
        vc_pull_battery(v, "battery pulled during a card operation");
        return 1;
    }
    return 0;
}

static uint64_t io_cycles(vcam *v, uint32_t bytes)
{
    double s = v->card_us * 1e-6 + (double)bytes / (v->card_kbs * 1000.0);
    return (uint64_t)(s * (double)VCAM_HZ);
}

void vc_pull_battery(vcam *v, const char *why)
{
    int i;
    if (v->dead) return;
    vc_note(v, "%s", why);
    for (i = 0; i < VC_MAX_FILES; i++) {
        vc_file *f = &v->f[i];
        if (!f->used) continue;
        if (f->f) fclose(f->f);
        /* The directory entry of a file still open for writing was never
         * brought up to date: after a restart it is empty. */
        if (f->wr && !v->cut_partial) {
            FILE *z = fopen(f->path, "wb"); if (z) fclose(z);
        }
        f->used = 0;
    }
    v->dead = 1;
}

static void fio_open(vcam *v, int create)
{
    char cam[128], path[512]; int i;
    gets_cam(v, R(0), cam, sizeof cam);
    R(0) = 0xFFFFFFFFu;
    if (card_op(v)) return;
    if (!card_ok(v) || map_path(v, cam, path, sizeof path)) goto out;
    if (v->fail_open && !--v->fail_open) { vc_note(v, "open refused: %s", cam); goto out; }
    if (v->odd) for (i = 0; i < VC_MAX_FILES; i++) if (v->f[i].used && !strcmp(v->f[i].path, path)) goto out;   /* only once at a time */
    for (i = 0; i < VC_MAX_FILES; i++) if (!v->f[i].used) break;
    if (i == VC_MAX_FILES) { died(v, "too many open files (%s)", cam); goto out; }
    memset(&v->f[i], 0, sizeof v->f[i]);
    v->f[i].f = fopen(path, create ? "wb+" : "rb+");
    if (!v->f[i].f && !create) v->f[i].f = fopen(path, "rb");
    if (!v->f[i].f) goto out;
    { struct stat st; if (stat(path, &st) || S_ISDIR(st.st_mode)) { fclose(v->f[i].f); goto out; } }
    v->f[i].used = 1; v->f[i].wr = create;
    fseek(v->f[i].f, 0, SEEK_END); v->f[i].size = ftell(v->f[i].f);
    snprintf(v->f[i].path, sizeof v->f[i].path, "%s", path);
    snprintf(v->f[i].cam, sizeof v->f[i].cam, "%s", cam);
    R(0) = (uint32_t)i + 3;
out:
    if (v->trace) vc_note(v, "%s %s -> %d", create ? "create" : "open", cam, (int)R(0));
    block(v, T_SLEEP, io_cycles(v, 4096));
}

static vc_file *fio_h(vcam *v, uint32_t h)
{
    if (h < 3 || h >= 3 + VC_MAX_FILES || !v->f[h - 3].used) {
        died(v, "bad file handle %d from 0x%08X", (int)h, R(14));
        return NULL;
    }
    return &v->f[h - 3];
}

static void fio_read(vcam *v)
{
    vc_file *f = fio_h(v, R(0));
    uint32_t buf = R(1), n = R(2); uint8_t *p; size_t got = 0;
    if (!f) return;
    settle_all(v);
    if (card_op(v)) return;
    if (!card_ok(v)) { R(0) = 0xFFFFFFFFu; block(v, T_SLEEP, io_cycles(v, 0)); return; }
    if (v->zero_reads && rnd(v) % (uint32_t)v->zero_reads == 0) n = 0;
    else if (v->short_reads && n > 512 && rnd(v) % (uint32_t)v->short_reads == 0)
        n = (n / 2 + rnd(v) % (n / 2)) & ~511u;
    if (n) {
        if (!v->dma_invalidates) { /* nothing: stale lines stay stale */ }
        else cpu_clean_range(&v->c, buf, n, 1);
        p = cpu_dma(&v->c, buf, n);
        if (!p) { died(v, "card read into 0x%08X, not RAM", buf); return; }
        if ((buf & 0x0FFFFFFFu) < v->c.keep_hi && (buf & 0x0FFFFFFFu) + n > v->c.keep_lo) { died(v, "card read over the program, into 0x%08X", buf); return; }
        fseek(f->f, f->pos, SEEK_SET);
        got = fread(p, 1, n, f->f);
        f->pos += (long)got;
    }
    v->card_reads++; v->bytes_read += got;
    R(0) = (uint32_t)got;
    block(v, T_SLEEP, io_cycles(v, (uint32_t)got));
}

static void fio_write(vcam *v)
{
    vc_file *f = fio_h(v, R(0));
    uint32_t buf = R(1), n = R(2), late; uint8_t *p;
    if (!f) return;
    settle_all(v);
    if (card_op(v)) return;
    if (!card_ok(v)) { R(0) = 0xFFFFFFFFu; block(v, T_SLEEP, io_cycles(v, 0)); return; }
    if (v->fail_write && !--v->fail_write) {
        vc_note(v, "write refused: %s", f->cam);
        R(0) = 0xFFFFFFFFu; block(v, T_SLEEP, io_cycles(v, 512)); return;
    }
    if (v->card_free_kb >= 0) {
        if ((long)(n >> 10) > v->card_free_kb) {
            vc_note(v, "card full: %s", f->cam);
            R(0) = 0xFFFFFFFFu; block(v, T_SLEEP, io_cycles(v, 512)); return;
        }
        v->card_free_kb -= (long)(n >> 10);
    }
    if (v->dma_cleans) cpu_clean_range(&v->c, buf, n, 0);
    p = cpu_dma(&v->c, buf, n);
    if (!p) { died(v, "card write from 0x%08X, not RAM", buf); return; }
    late = (uint32_t)v->lazy_write < n ? (uint32_t)v->lazy_write : n;
    fseek(f->f, f->pos, SEEK_SET);
    fwrite(p, 1, n - late, f->f);
    f->lazy_buf = buf + (n - late); f->lazy_n = late; f->lazy_pos = f->pos + (long)(n - late);
    f->pos += (long)n;
    if (f->pos > f->size) f->size = f->pos;
    v->card_writes++; v->bytes_written += n;
    R(0) = n;
    block(v, T_SLEEP, io_cycles(v, n));
}

/* struct: u16 attribute, u16, u32 size, u32 time, char name[] at +12 */
typedef struct { DIR *d; char dir[512]; int used; } finder;
static finder g_find[8];
#define FIND_AT 0x00044000u

static int find_fill(vcam *v, finder *fd, uint32_t out)
{
    struct dirent *e;
    for (;;) {
        char p[1024]; struct stat st;
        e = readdir(fd->d);
        if (!e) return -1;
        if (e->d_name[0] == '.' && strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) continue;
        snprintf(p, sizeof p, "%s/%s", fd->dir, e->d_name);
        if (stat(p, &st)) continue;
        cpu_poke16(&v->c, out, S_ISDIR(st.st_mode) ? 0x10 : 0x20);
        cpu_poke16(&v->c, out + 2, 0);
        cpu_poke32(&v->c, out + 4, (uint32_t)st.st_size);
        cpu_poke32(&v->c, out + 8, (uint32_t)st.st_mtime);
        puts_cam(v, out + 12, e->d_name);
        return 0;
    }
}

static void fio_find_first(vcam *v)
{
    char cam[128], path[512]; uint32_t out = R(1); int i;
    gets_cam(v, R(0), cam, sizeof cam);
    R(0) = 1;
    settle_all(v);
    if (card_op(v)) return;
    for (i = 0; i < 8; i++) if (!g_find[i].used) break;
    if (i == 8) { died(v, "directory searches left open"); return; }
    if (card_ok(v) && !map_path(v, cam, path, sizeof path) && !(v->odd && cam[0] && cam[strlen(cam) - 1] == '/')) {
        g_find[i].d = opendir(path);
        if (g_find[i].d) {
            snprintf(g_find[i].dir, sizeof g_find[i].dir, "%s", path);
            g_find[i].used = 1;
            if (find_fill(v, &g_find[i], out)) { closedir(g_find[i].d); g_find[i].used = 0; R(0) = 5; }
            else R(0) = FIND_AT + (uint32_t)i * 0x104;
        }
    }
    block(v, T_SLEEP, io_cycles(v, 2048));
}

static void fio_find_next(vcam *v)
{
    int i = (int)((R(0) - FIND_AT) / 0x104);
    if (R(0) < FIND_AT || i >= 8 || !g_find[i].used) { died(v, "FindNext on a bad cookie 0x%08X", R(0)); return; }
    R(0) = find_fill(v, &g_find[i], R(1)) ? 0xFFFFFFFFu : 0;
    v->c.cyc += io_cycles(v, 0) / 16;
    v->c.r[15] = R(14);
}

/* ------------------------------------------------------------- properties */

const vc_prop *vc_prop_find(const vcam *v, uint32_t id)
{
    int i; for (i = 0; i < v->np; i++) if (v->p[i].id == id) return &v->p[i];
    return NULL;
}

static void prop_store(vcam *v, uint32_t id, const uint32_t *val, int len)
{
    int i, k;
    for (i = 0; i < v->np; i++) if (v->p[i].id == id) break;
    if (i == v->np) { if (v->np == 64) return; v->np++; }
    v->p[i].id = id; v->p[i].len = len;
    for (k = 0; k < 8; k++) v->p[i].v[k] = k * 4 < len ? val[k] : 0;
}

static void prop_queue(vcam *v, int slave, uint32_t id)
{
    int next = (v->pq_tail + 1) % 256;
    if (next == v->pq_head) return;
    v->pq[v->pq_tail].slave = slave; v->pq[v->pq_tail].id = id;
    v->pq_tail = next;
}

void vc_prop_set(vcam *v, uint32_t id, uint32_t val)
{
    int s, i;
    prop_store(v, id, &val, 4);
    for (s = 0; s < v->nsl; s++)
        for (i = 0; i < v->sl[s].n; i++)
            if (v->sl[s].list[i] == id) prop_queue(v, s, id);
}

/* Canon's property task: calls one handler at a time, and waits for it to
 * say it is done before calling the next. */
static void prop_pump(vcam *v)
{
    int i; vc_task *t = NULL; int slave; uint32_t id; const vc_prop *p;
    if (v->pq_head == v->pq_tail) return;
    for (i = 0; i < VC_MAX_TASKS; i++) if (v->t[i].state != T_FREE && v->t[i].prop) { t = &v->t[i]; break; }
    if (!t) {
        i = task_new(v, "PropMgr", 0x14, 0x2000, RET_CALL, 0);
        if (i < 0) return;
        t = &v->t[i]; t->prop = 1; t->state = T_SUSP;
    }
    if (t->state != T_SUSP) return;            /* still in the last one */
    slave = v->pq[v->pq_head].slave; id = v->pq[v->pq_head].id;
    v->pq_head = (v->pq_head + 1) % 256;
    memset(t->r, 0, sizeof t->r);
    t->r[13] = t->stack_hi - 36; t->r[14] = RET_CALL; t->cpsr = 0x13;
    if (id == 0) {                             /* hand over the token */
        t->r[0] = 0x00045000u + (uint32_t)slave * 16;
        t->r[15] = v->sl[slave].token;
    } else {
        int k;
        p = vc_prop_find(v, id);
        if (!p) return;
        for (k = 0; k < 8; k++) cpu_poke32(&v->c, PROPBUF_AT + 4u * (uint32_t)k, p->v[k]);
        t->r[0] = id; t->r[1] = v->sl[slave].priv; t->r[2] = PROPBUF_AT; t->r[3] = (uint32_t)p->len;
        t->r[15] = v->sl[slave].handler;
    }
    t->state = T_READY;
}

/* ------------------------------------------------------------------ GUI */

static const uint32_t canon_pal[16] = {     /* a plausible Canon menu set */
    0x00FC0000, 0x03100000, 0x03EB0000, 0x03600000, 0x0350A060, 0x03905020,
    0x03C00000, 0x0340E030, 0x00800000, 0x03A02040, 0x03703050, 0x03D01000,
    0x03304080, 0x03804000, 0x00FC0000, 0x03B40000
};

static void canon_palette(vcam *v)
{
    int i;
    for (i = 0; i < 16; i++) {
        cpu_poke32(&v->c, A_PB_PALETTE + (uint32_t)i * 12 + 8, canon_pal[i]);
        v->pal[i] = v->pal_latched[i] = canon_pal[i];
    }
}

static uint8_t canon_dot(int style, int x, int y)
{
    int c = style == 0 ? 1 : (y % 28 < 2 ? 6 : (y / 28 % 2 ? 3 : 1));
    if (style == 2) c = (x / 30 + y / 24) % 2 ? 1 : 10;
    return (uint8_t)(c | (c << 4));
}

static void canon_paint(vcam *v, int style)
{
    int x, y;
    if (!v->display_on) return;
    v->canon_paints++; v->canon_style = style;
    for (y = 0; y < 240; y++)
        for (x = 0; x < 360; x++) v->c.ram[VRAM_AT + (uint32_t)(y * 360 + x)] = canon_dot(style, x, y);
}

/* Does the back screen show something that isn't Canon's? */
int vc_painted_over(vcam *v)
{
    int x, y, n = 0;
    if (!v->display_on) return 0;
    for (y = 0; y < 240; y++)
        for (x = 0; x < 360; x++) n += v->c.ram[VRAM_AT + (uint32_t)(y * 360 + x)] != canon_dot(v->canon_style, x, y);
    return n > 1000;
}

/* What the program has taken from the memory pool, in KB. */
int vc_heap_kb(vcam *v)
{
    int i; uint32_t n = 0;
    for (i = 0; i < v->nheap; i++) n += v->heap[i].n;
    return (int)(n >> 10) - v->heap_used_kb;
}

static void canon_display(vcam *v, int on)
{
    int i; static const int ms[3] = { 30, 90, 200 };
    if (on == v->display_on) return;
    v->display_on = on;
    for (i = 0; i < 3; i++) v->paint_at[i] = on ? v->c.cyc + (uint64_t)ms[i] * (VCAM_HZ / 1000) : 0;
    cpu_poke32(&v->c, A_DISPLAY_ON, (uint32_t)on);
    if (on) canon_palette(v);
    vc_note(v, "screen %s", on ? "on" : "off");
}

/* Playback: Canon points the layer at its own photo, whatever it was at. */
static void canon_photo(vcam *v)
{
    uint32_t i;
    for (i = 0; i < 259200; i++) v->c.ram[PHOTO_AT + i] = i % 6 == 0 || i % 6 == 2 ? 0 : 90;
    cpu_poke32(&v->c, A_PHOTO, PHOTO_AT);
    v->photo = v->photo_next = PHOTO_AT; v->photo_on = 1;
}

int vc_layer(vcam *v) { return !v->photo_on || !v->photo ? 0 : v->photo == PHOTO_AT ? 1 : 2; }

static void canon_mode(vcam *v, int menu, int play)
{
    if (play && !v->in_play) canon_photo(v);
    if (menu == v->in_menu && play == v->in_play) return;
    v->in_menu = menu; v->in_play = play;
    cpu_poke32(&v->c, A_MENU, (uint32_t)(menu ? 0x51000 : 0));
    cpu_poke32(&v->c, A_PLAY, (uint32_t)(play ? 0x52000 : 0));
    canon_display(v, menu || play);
    canon_paint(v, menu ? 1 : 2);
    vc_prop_set(v, 0x80020000u, menu || play ? 0 : 4);
}

static void canon_menu_now(vcam *v)
{
    if (!v->menu_at) return;
    v->menu_at = 0;
    canon_mode(v, v->menu_to, 0);
    v->stuck = v->menu_sticks && v->in_menu && !v->pressed;
}

/* A button that reached Canon. */
static void canon_button(vcam *v, uint32_t code)
{
    canon_menu_now(v);
    if (v->stuck) { vc_note(v, "Canon: no answer to button %u", code); return; }
    v->auto_off_at = v->auto_off_s ? v->c.cyc + (uint64_t)v->auto_off_s * VCAM_HZ : FOREVER;
    v->review_until = 0;
    switch (code) {
    case 3:                                                    /* MENU */
        if (v->c.cyc < v->half_until) { vc_note(v, "Canon: MENU, but not now"); break; }
        v->menu_to = !v->in_menu; v->menu_at = v->c.cyc + (uint64_t)v->menu_ms * (VCAM_HZ / 1000) + 1;
        break;
    case 6: canon_mode(v, 0, !v->in_play); break;              /* PLAY */
    case 7:                                                    /* TRASH */
        if (v->in_play) { cpu_poke32(&v->c, A_PLAY_ERASE, 0x53000); vc_note(v, "Canon: erase dialog"); }
        break;
    case 0: case 1:
        if (v->in_menu) canon_paint(v, 1);
        else if (!v->in_play) vc_note(v, "Canon: exposure dial %s", code ? "down" : "up");
        break;
    default: break;
    }
}

static void gui_post(vcam *v, uint32_t type, uint32_t param, uint32_t obj, uint32_t arg)
{
    static uint32_t slot;
    uint32_t a = EVENTS_AT + (slot++ % 32) * 16;
    vc_obj *q = obj_at(v, cpu_peek32(&v->c, A_GUI_QUEUE));
    if (!q) return;
    if (!v->gui_ours) {                 /* Canon's own task takes care of it */
        if (type == 0) { v->buttons++; canon_button(v, param); }
        return;
    }
    cpu_poke32(&v->c, a, type); cpu_poke32(&v->c, a + 4, param);
    cpu_poke32(&v->c, a + 8, obj); cpu_poke32(&v->c, a + 12, arg);
    if (q->count >= VC_QLEN) { died(v, "the button queue overflowed: nobody is reading it"); return; }
    q->msg[(q->head + q->count) % VC_QLEN] = a;
    q->count++;
    obj_wake(v, q);
}

int vc_button(const char *n)
{
    static const struct { const char *n; int c; } b[] = {
        {"wheel-up", 0}, {"wheel-down", 1}, {"set", 2}, {"menu", 3}, {"info", 4},
        {"jump", 5}, {"play", 6}, {"trash", 7}, {"zoom-in", 8}, {"zoom-out", 10},
        {"print", 12}, {"release", 14}, {"up", 15}, {"up-right", 16}, {"up-left", 17},
        {"right", 18}, {"left", 19}, {"down-right", 20}, {"down-left", 21}, {"down", 22},
    };
    size_t i;
    for (i = 0; i < sizeof b / sizeof *b; i++) if (!strcmp(b[i].n, n)) return b[i].c;
    return -1;
}

void vc_press(vcam *v, int code)
{
    v->pressed++;
    gui_post(v, 0, (uint32_t)code, 0, 0);
    if (code >= 15 && code <= 22) gui_post(v, 0, 14, 0, 0);
}

/* The shutter button half down: whatever the screen shows goes away. That
 * MENU does nothing meanwhile is how later cameras do it. */
void vc_half_press(vcam *v, int ms)
{
    v->menu_at = 0; v->review_until = 0;
    v->half_until = v->c.cyc + (uint64_t)ms * (VCAM_HZ / 1000);
    v->auto_off_at = v->auto_off_s ? v->c.cyc + (uint64_t)v->auto_off_s * VCAM_HZ : FOREVER;
    vc_note(v, "shutter button half down");
    if (v->stuck) return;
    canon_mode(v, 0, 0);
    canon_display(v, 0);
}

/* A photo: Canon writes the file while the program goes on running. */
int vc_shoot(vcam *v, const char *cr2, const char *jpg)
{
    char dir[512], out[600]; const char *src; int k;
    if (!v->card_in) return -1;
    v->menu_at = 0;
    if (v->in_menu || v->in_play) canon_mode(v, 0, 0);
    if (++v->file_number > 9999) { v->file_number = 1; v->folder_number++; }
    snprintf(dir, sizeof dir, "%s/DCIM", v->card); mkdir(dir, 0777);
    snprintf(dir, sizeof dir, "%s/DCIM/%03dEOS5D", v->card, v->folder_number); mkdir(dir, 0777);
    for (k = 0; k < 2; k++) {
        FILE *a, *b; static char buf[1 << 16]; size_t n;
        src = k ? jpg : cr2;
        if (!src || !*src) continue;
        snprintf(out, sizeof out, "%s/%s_%04d.%s", dir, v->adobe ? "_MG" : "IMG", v->file_number, k ? "JPG" : "CR2");
        a = fopen(src, "rb"); b = fopen(out, "wb");
        if (!a || !b) { if (a) fclose(a); if (b) fclose(b); return -1; }
        while ((n = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, n, b);
        fclose(a); fclose(b);
    }
    v->auto_off_at = v->auto_off_s ? v->c.cyc + (uint64_t)v->auto_off_s * VCAM_HZ : FOREVER;
    canon_display(v, 0);
    if (v->nlate == 64) return -1;
    k = v->nlate++;
    v->late[k].at = v->c.cyc + (uint64_t)v->photo_ms * (VCAM_HZ / 1000);
    v->late[k].folder = (uint32_t)v->folder_number; v->late[k].number = (uint32_t)v->file_number;
    vc_note(v, "photo IMG_%04d", v->file_number);
    return 0;
}

/* It is on the card. Nobody has written down how long that takes on a 5D. */
static void photo_done(vcam *v)
{
    vc_prop_set(v, 0x02010000u, v->late[0].folder);
    vc_prop_set(v, 0x02010002u, v->late[0].number);
    memmove(v->late, v->late + 1, (size_t)--v->nlate * sizeof *v->late);
    if (v->review_s && !v->in_menu && !v->in_play && !v->off) {
        canon_display(v, 1); canon_paint(v, 2);
        v->review_until = v->c.cyc + (uint64_t)v->review_s * VCAM_HZ;
    }
}

void vc_power_switch_off(vcam *v)
{
    vc_note(v, "power switch off");
    v->off = 1; v->menu_at = 0;
    canon_mode(v, 0, 0);
    vc_prop_set(v, 0x80010001u, 0);
    gui_post(v, 3, 14, 0, 0);
    v->auto_off_at = v->c.cyc + (uint64_t)(v->off_ms ? v->off_ms : 1000) * (VCAM_HZ / 1000);
}

/* ------------------------------------------------------------- printing */

static void cam_format(vcam *v, char *out, size_t n, uint32_t fmt, uint32_t ap)
{
    size_t k = 0; uint32_t a = fmt;
#define PUT(ch) do { if (k + 1 < n) out[k] = (char)(ch); k++; } while (0)
    for (;;) {
        char ch = (char)cpu_peek8(&v->c, a++);
        if (!ch) break;
        if (ch != '%') { PUT(ch); continue; }
        {
            char spec[16] = "%", tmp[160]; size_t s = 1;
            for (;;) {
                ch = (char)cpu_peek8(&v->c, a++);
                if (ch == 'l' || ch == 'h') continue;
                if (s < sizeof spec - 2) spec[s++] = ch;
                if (!strchr("0123456789-+ #.", ch)) break;
            }
            spec[s] = 0;
            if (ch == 's') { char q[128]; gets_cam(v, cpu_peek32(&v->c, ap), q, sizeof q); ap += 4; snprintf(tmp, sizeof tmp, "%s", q); }
            else if (ch == '%') snprintf(tmp, sizeof tmp, "%%");
            else if (ch) { snprintf(tmp, sizeof tmp, spec, cpu_peek32(&v->c, ap)); ap += 4; }
            else break;
            for (s = 0; tmp[s]; s++) PUT(tmp[s]);
        }
    }
    if (n) out[k < n ? k : n - 1] = 0;
#undef PUT
}

/* What Magic Lantern's 2012 build asks for while the camera starts: nine
 * tasks, none with more than 8 KB. */
#define MOST_STACK 0x2000u
#define ALL_STACKS 57344u

/* --------------------------------------------------------------- memory */

#define POOL_LO 0x00280000u

static void heap_boot(vcam *v, uint32_t top)
{
    /* Canon's own share, in pieces, so that the free space is not one run */
    static const struct { uint32_t off, kb; } used[] = {
        {0, 2300}, {2560, 1400}, {4600, 900}, {6600, 0}
    };
    size_t i; v->nheap = 0;
    for (i = 0; i < 3; i++) {
        v->heap[v->nheap].a = POOL_LO + used[i].off * 1024;
        v->heap[v->nheap].n = used[i].kb * 1024; v->heap[v->nheap].want = 0; v->nheap++;
    }
    v->heap[v->nheap].a = top; v->heap[v->nheap].n = 0; v->nheap++;
    v->heap_used_kb = 4600;
}

static uint32_t heap_alloc(vcam *v, uint32_t n)
{
    int i; uint32_t want = n;
    n = (n + 31) & ~31u;
    if (v->heap_most_kb && vc_heap_kb(v) + (int)(n >> 10) > v->heap_most_kb) return 0;
    for (i = 0; i + 1 < v->nheap; i++) {
        uint32_t lo = v->heap[i].a + v->heap[i].n, hi = v->heap[i + 1].a;
        if (hi - lo >= n + 32) {
            if (v->nheap == 256) return 0;
            memmove(&v->heap[i + 2], &v->heap[i + 1], (size_t)(v->nheap - i - 1) * sizeof *v->heap);
            v->heap[i + 1].a = lo + 16; v->heap[i + 1].n = n;   /* 16: odd on purpose */
            v->heap[i + 1].want = want;
            v->c.may[0].n = v->c.may[1].n = 0;
            v->nheap++;
            return lo + 16;
        }
    }
    return 0;
}

static void heap_free(vcam *v, uint32_t a)
{
    int i;
    if (!a) return;
    for (i = 0; i < v->nheap; i++)
        if (v->heap[i].a == a && v->heap[i].n) {
            uint32_t n = v->heap[i].n;
            memmove(&v->heap[i], &v->heap[i + 1], (size_t)(v->nheap - i - 1) * sizeof *v->heap);
            v->nheap--;
            v->c.may[0].n = v->c.may[1].n = 0;
            if (v->photo - (a & 0x0FFFFFFFu) < n || v->photo_next - (a & 0x0FFFFFFFu) < n) died(v, "FreeMemory(0x%08X): the screen still shows what is in it", a);
            return;
        }
    died(v, "FreeMemory(0x%08X): never allocated, from 0x%08X", a, R(14));
}

/* ----------------------------------------------------- hardware registers */

static uint8_t g_bootflags[0x80];

static uint32_t io_read(void *ctx, uint32_t a, int size)
{
    vcam *v = ctx; uint32_t x = 0;
    (void)size;
    if (a >= 0xF8000000u && a < 0xF8000080u) { memcpy(&x, g_bootflags + (a & 0x7C), 4); return x; }
    if (a == 0xFFFF8AE0u) return 0xE52DE004u;   /* the first words of the    */
    if (a == 0xFFFF89F0u) return 0xE92D41F0u;   /* boot-switch routines      */
    if (a == 0xFFFF4074u) return 0xE92D4010u;
    if (a == 0xFF810FF4u) return 0xFF811080u;   /* a string pointer it loads */
    if (a >= 0xC0F14080u && a < 0xC0F140C0u) {
        vc_note(v, "palette register read: nothing on the camera does that");
        return v->pal[(a >> 2) & 15];
    }
    return 0;
}

/* A line in the boot trace for each system register; runs of the same cache
 * operation are one line. */
static void cp15_write_seen(void *ctx, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t x)
{
    vcam *v = ctx; uint32_t what = crn << 16 | crm << 8 | op2; int by_line = crn == 7 && (op2 == 1 || op2 == 2);
    if (!v->boot_trace || v->kernel_up) return;
    if (by_line && v->boot_last == what) return;
    v->boot_last = what;
    if (by_line) fprintf(v->boot_trace, "cp15 c%u,c%u,%u by line\n", crn, crm, op2);
    else fprintf(v->boot_trace, "cp15 c%u,c%u,%u %08X\n", crn, crm, op2, x);
}

static void io_write(void *ctx, uint32_t a, uint32_t x, int size)
{
    vcam *v = ctx;
    (void)size;
    if (v->boot_trace && !v->kernel_up) fprintf(v->boot_trace, "write %08X %08X\n", a, x);
    if (a >= 0xF8000000u && a < 0xFFFFFFFFu) { died(v, "wrote 0x%08X to flash at 0x%08X", x, a); v->flash_writes++; return; }
    if (a >= 0xC0F14080u && a < 0xC0F140C0u) {
        if (!v->display_on) vc_note(v, "palette written with the screen off");
        v->pal[(a >> 2) & 15] = x; v->pal_writes++;
        return;
    }
    if (a == 0xC0F14078u) { memcpy(v->pal_latched, v->pal, sizeof v->pal); return; }
    if ((a & ~3u) == 0xC02200A0u) { v->leds = (v->leds & ~1) | ((x & 0xFF) == 0x46); return; }
    if ((a & ~3u) == 0xC02200F0u) { v->leds = (v->leds & ~2) | (((x & 0xFF) == 0x46) << 1); return; }
}

/* Filmback may write to memory of its own, and to the few places of Canon's
 * that it is known to touch. Everything else is a stray write, and on a real
 * camera nobody would ever know what it did. */
static int may_write(void *ctx, uint32_t a, uint32_t pc)
{
    static const struct { uint32_t lo, n; } canons[] = {
        {0x00029380u, 192},              /* its copy of the palette          */
        {0x00001BCCu, 4}, {0x0000F654u, 4},      /* the button task's, the dial's */
        {0xC0F14078u, 4}, {0xC0F14080u, 64}, {0xC02200A0u, 4}, {0xC02200F0u, 4}   /* palette, lights */
    };
    vcam *v = ctx; const vc_task *t; uint32_t lo, n; size_t i;
    static int turn;
    if (v->cur < 0 || pc < 0x980000u || pc >= 0xA00000u) return 1;
    t = &v->t[v->cur];
    if (!strcmp(t->name, "boot") || !strcmp(t->name, "tRoot")) return 1;       /* Canon's own start-up */
    lo = 0x980000u; n = 0x80000u;
    if (a - lo < n) goto yes;
    lo = t->stack_lo; n = t->stack_hi - t->stack_lo;
    if (a - lo < n) goto yes;
    /* one of its tasks may hand another something on its stack */
    for (i = 0; i < VC_MAX_TASKS; i++) if (v->t[i].state != T_FREE && !strncmp(v->t[i].name, "Filmback", 8)) {
        lo = v->t[i].stack_lo; n = v->t[i].stack_hi - lo;
        if (a - lo < n) goto yes;
    }
    for (i = 0; i < (size_t)v->nheap; i++) { lo = v->heap[i].a; n = v->heap[i].want; if (a - lo < n) goto yes; }
    lo = cpu_peek32(&v->c, A_VRAM) & 0x0FFFFFFFu; n = 720 / 2 * 240;
    if (a - lo < n) goto yes;
    for (i = 0; i < sizeof canons / sizeof *canons; i++) if (a - canons[i].lo < canons[i].n) return 1;
    return 0;
yes:
    turn ^= 1; v->c.may[turn].lo = lo; v->c.may[turn].n = n;
    return 1;
}

/* -------------------------------------------------------- the ROM itself */

static void ret(vcam *v, uint32_t x) { R(0) = x; v->c.r[15] = R(14); }

static void canon_startup(vcam *v)
{
    /* What Canon's own start-up tasks have done by the time anyone looks. */
    vc_obj *q = obj_new(v, "GuiQueue", 1, 0), *s = obj_new(v, "GuiSem", 0, 1);
    cpu_poke32(&v->c, A_GUI_QUEUE, q->addr); obj_sync(v, q);
    cpu_poke32(&v->c, A_GUI_SEM, s->addr);   obj_sync(v, s);
    v->booted_gui = 1;
    {   /* Canon's GUI task, blocked on its queue */
        int i = task_new(v, "GuiMainTask", 0x17, 0x2000, RET_CALL, 0);
        v->t[i].state = T_SUSP;
    }
    cpu_poke32(&v->c, A_VRAM, VRAM_AT | VCAM_ALIAS);
    if (v->layer_how != 2) canon_photo(v); else cpu_poke32(&v->c, A_PHOTO, 0);
    cpu_poke32(&v->c, A_BMP_READY, 1);
    cpu_poke32(&v->c, 0x0000F654u, 0xFF814618u);
    canon_palette(v);
    v->auto_off_at = v->auto_off_s ? v->c.cyc + (uint64_t)v->auto_off_s * VCAM_HZ : FOREVER;
}

void vc_hle(vcam *v, uint32_t pc)
{
    char s[256];
    if (v->boot_trace && !v->kernel_up) {
        fprintf(v->boot_trace, "call %08X %08X %08X %08X %08X", pc, R(0), R(1), R(2), R(3));
        /* these two take more than four */
        if (pc == 0xFFB534B8u) fprintf(v->boot_trace, " %08X %08X", cpu_peek32(&v->c, R(13)), cpu_peek32(&v->c, R(13) + 4));
        if (pc == 0xFFB18B40u) fprintf(v->boot_trace, " %08X", cpu_peek32(&v->c, R(13)));
        fputc('\n', v->boot_trace);
    }

    switch (pc) {

    case RET_TASK:
        vc_note(v, "task %s ended", v->t[v->cur].name);
        if (v->t[v->cur].ours && vc_stack_left(v, v->cur) < v->least_stack) v->least_stack = vc_stack_left(v, v->cur);
        v->t[v->cur].state = T_FREE; v->cur = -1;
        return;
    case RET_CALL:
        v->t[v->cur].state = T_SUSP; v->cur = -1;
        return;

    /* ---- start-up ---- */
    case 0xFF810318u: {                      /* copy the initialized data */
        uint32_t d = R(1), k;
        for (k = 0; k < R(2); k++) cpu_poke32(&v->c, d + 4 * k, 0);
        /* Canon's own variables above that start out clear as well */
        memset(v->c.ram, 0, 0x1900);
        memset(v->c.ram + 0x2EF50, 0, 0x280000 - 0x2EF50);
        ret(v, 0); return; }
    case 0xFF810E84u: case 0xFFB45FCCu: case 0xFFB35004u: case 0xFF810764u:
    case 0xFF810A64u: case 0xFFB464CCu: case 0xFFB56278u: case 0xFFB51D30u:
    case 0xFFB5ADF8u: case 0xFF810F14u: case 0xFFB4B664u: case 0xFFB4C0DCu:
    case 0xFF810B60u: case 0xFF810A38u: case 0xFF810F58u: case 0xFF810F3Cu:
    case 0xFF810F84u: case 0xFFB33DFCu: case 0xFFB48728u: case 0xFFB2B114u:
    case 0xFFB10D68u: case 0xFFB291ACu: case 0xFFB2D814u: case 0xFFB189A4u:
    case 0xFFB18668u: case 0xFFB12828u: case 0xFFB2A3E0u: case 0xFFB14C44u:
    case 0xFFB1FDACu: case 0xFFB136CCu: case 0xFFB1DC44u: case 0xFFB1C004u:
    case 0xFFB14F6Cu: case 0xFFB29918u: case 0xFFB2979Cu: case 0xFFB2DA7Cu:
    case 0xFFB110BCu: case 0xFFB2CB40u: case 0xFFB2DBFCu: case 0xFFB2DC58u:
    case 0xFFB291E8u: case 0xFFB20534u: case 0xFFB20A5Cu: case 0xFFB2DAF4u:
    case 0xFF8B7DB0u: case 0xFFB207B8u: case 0xFFB2AD78u: case 0xFFB20698u:
    case 0xFFB1FA38u:
        ret(v, 0); return;
    case 0xFF8108C0u: ret(v, 0x00280000u); return;
    case 0xFFB2F5CCu:                        /* the AllocateMemory pool */
        vc_note(v, "memory pool 0x%06X..0x%06X", R(0), R(1));
        heap_boot(v, R(1)); ret(v, 0); return;
    case 0xFFB534B8u: {                      /* kernelInit(root, ...) */
        int i = task_new(v, "tRoot", 0, 0x4000, R(0), 0);
        v->t[i].r[0] = R(2); v->t[i].r[1] = 0x00280000u - R(2);
        v->t[v->cur].state = T_FREE;         /* it never comes back */
        v->cur = -1;
        vc_note(v, "kernel started");
        return; }
    case 0xFFB22394u:                        /* the serial shell: no one */
        v->kernel_up = 1; v->kernel_at = v->c.cyc;
        ret(v, 0); return;

    /* ---- tasks ---- */
    case 0xFFB18B40u: {
        uint32_t entry = R(3), arg = ARG(4); int i;
        gets_cam(v, R(0), s, sizeof s);
        if (entry >= 0xF0000000u) {
            v->init_entry = entry;
            vc_note(v, "Canon's start-up task created");
            ret(v, 0); return;
        }
        /* The main program says which part of it never changes. */
        if (entry >= 0x984000u && entry < 0xA00000u && !v->c.keep_hi) {
            uint32_t end = cpu_peek32(&v->c, 0x984000u + 52);
            if (cpu_peek32(&v->c, 0x984000u) == 0x314D4246u && end > 0x984000u && end < 0xA00000u) { v->c.keep_lo = 0x984000u; v->c.keep_hi = end; }
        }
        /* Stacks come out of the system's own memory. How much of that a 5D
         * has left, nobody has written down; only what others have taken. */
        {
            uint32_t sum = R(2); int k;
            for (k = 0; k < VC_MAX_TASKS; k++) if (v->t[k].state != T_FREE && v->t[k].ours) sum += v->t[k].stack_hi - v->t[k].stack_lo;
            if (R(2) > MOST_STACK || sum > ALL_STACKS) {
                died(v, "task %s asks for a stack of %u bytes, %u with the others: more than anybody has on a 5D", s, R(2), sum);
                return;
            }
        }
        i = task_new(v, s, (int)R(1), R(2), entry, arg);
        if (i >= 0) v->t[i].ours = 1;
        vc_note(v, "task %s: entry 0x%08X, priority %d, stack %d", s, entry, (int)R(1), (int)R(2));
        ret(v, i < 0 ? 1u : 0u); return; }
    case 0xFFB18D44u: {
        int i = task_by_id(v, R(0));
        if (i < 0) died(v, "DeleteTask(0x%X): no such task", R(0));
        else {
            vc_note(v, "task %s deleted", v->t[i].name); v->t[i].state = T_FREE;
            if (!strcmp(v->t[i].name, "GuiMainTask")) v->gui_ours = 1;
        }
        ret(v, 0); return; }
    case 0xFFB19700u: {
        int i; uint32_t id = 25;             /* 25: not found */
        gets_cam(v, R(0), s, sizeof s);
        for (i = 0; i < VC_MAX_TASKS; i++)
            if (v->t[i].state != T_FREE && !strcmp(v->t[i].name, s)) id = (uint32_t)v->t[i].id;
        ret(v, id); return; }
    case 0xFFB57898u: ret(v, v->cur >= 0 ? (uint32_t)v->t[v->cur].id : 0); return;
    case 0xFFB187F4u: { uint32_t ms = R(0); R(0) = 0; block(v, T_SLEEP, ms_cycles(ms)); return; }

    /* ---- semaphores and queues ---- */
    case 0xFFB17EA0u: case 0xFFB1F578u: {
        vc_obj *o; gets_cam(v, R(0), s, sizeof s);
        o = obj_new(v, s, 0, pc == 0xFFB1F578u ? 1 : (int)R(1));
        if (o) obj_sync(v, o);
        ret(v, o ? o->addr : 0); return; }
    case 0xFFB1828Cu: {
        vc_obj *o = obj_at(v, R(0)); uint32_t ms = R(1);
        if (!o) { died(v, "take_semaphore(0x%08X) from 0x%08X", R(0), R(14)); return; }
        if (o->count > 0) { o->count--; obj_sync(v, o); ret(v, 0); return; }
        v->t[v->cur].obj = (int)(o - v->o); v->t[v->cur].out = 0;
        R(0) = 9; block(v, T_SEM, ms ? ms_cycles(ms) : FOREVER); return; }
    case 0xFFB18430u: {
        vc_obj *o = obj_at(v, R(0));
        if (!o) { died(v, "give_semaphore(0x%08X) from 0x%08X", R(0), R(14)); return; }
        o->count = 1; ret(v, 0); obj_wake(v, o); return; }
    case 0xFFB16D84u: {
        vc_obj *o; gets_cam(v, R(0), s, sizeof s);
        o = obj_new(v, s, 1, 0);
        if (o) obj_sync(v, o);
        ret(v, o ? o->addr : 1); return; }
    case 0xFFB170FCu: {
        vc_obj *o = obj_at(v, R(0)); uint32_t out = R(1), ms = R(2);
        if (!o) { died(v, "msg_queue_receive(0x%08X) from 0x%08X", R(0), R(14)); return; }
        if (o->count > 0) {
            cpu_poke32(&v->c, out, o->msg[o->head]);
            o->head = (o->head + 1) % VC_QLEN; o->count--; obj_sync(v, o);
            ret(v, 0); return;
        }
        v->t[v->cur].obj = (int)(o - v->o); v->t[v->cur].out = out;
        R(0) = 9; block(v, T_QUEUE, ms ? ms_cycles(ms) : FOREVER); return; }
    case 0xFFB1757Cu: {
        vc_obj *o = obj_at(v, R(0)); uint32_t m = R(1);
        if (!o) { died(v, "msg_queue_post(0x%08X) from 0x%08X", R(0), R(14)); return; }
        if (o->count >= VC_QLEN) { ret(v, 1); return; }
        o->msg[(o->head + o->count) % VC_QLEN] = m; o->count++;
        ret(v, 0); obj_wake(v, o); return; }

    /* ---- memory ---- */
    case 0xFFB2F664u: {
        uint32_t n = R(0), a = heap_alloc(v, n);
        if (v->trace) vc_note(v, "AllocateMemory(%u) = 0x%08X", n, a);
        ret(v, a); return; }
    case 0xFFB2F680u: { uint32_t a = R(0); ret(v, 0); heap_free(v, a); return; }
    case 0xFFB2F750u: {
        uint32_t fr = 0, big = 0; int i;
        for (i = 0; i + 1 < v->nheap; i++) {
            uint32_t g = v->heap[i + 1].a - v->heap[i].a - v->heap[i].n;
            fr += g; if (g > big) big = g;
        }
        cpu_poke32(&v->c, R(0), v->heap[v->nheap - 1].a - POOL_LO);
        cpu_poke32(&v->c, R(1), fr);
        ret(v, 0); return; }
    case 0xFFB4CB08u: case 0xFFB2A56Cu: {
        uint32_t n = (R(0) + 63) & ~31u, a;
        if (v->brk < 0x00180000u) v->brk = 0x00180000u;
        if (v->brk + n > 0x00270000u) v->brk = 0x00180000u;
        a = v->brk + 16; v->brk += n;
        ret(v, pc == 0xFFB2A56Cu ? a | VCAM_ALIAS : a); return; }
    case 0xFFB4CB14u: case 0xFFB2A5B0u: ret(v, 0); return;
    case 0xFFB44664u: {                      /* memcpy, a word at a time */
        uint32_t d = R(0), q = R(1), n = R(2), k;
        for (k = 0; k < n; k++) cpu_poke8(&v->c, d + k, cpu_peek8(&v->c, q + k));
        v->c.cyc += 24 + (uint64_t)n;        /* about a cycle a byte */
        v->c.r[15] = R(14); return; }
    case 0xFFB44A44u: { uint32_t n = 0; while (cpu_peek8(&v->c, R(0) + n)) n++; v->c.cyc += 10 + 4 * n; ret(v, n); return; }
    case 0xFFB4474Cu: {
        uint32_t a = R(0), b = R(1); int x, y;
        do { x = cpu_peek8(&v->c, a++); y = cpu_peek8(&v->c, b++); v->c.cyc += 6; } while (x && x == y);
        ret(v, (uint32_t)(x - y)); return; }
    case 0xFFB211DCu: {                      /* vsnprintf */
        char out[1024]; uint32_t n = R(1) < sizeof out ? R(1) : (uint32_t)sizeof out;
        cam_format(v, out, n, R(2), R(3));
        if (n) puts_cam(v, R(0), out);
        v->c.cyc += 600; ret(v, (uint32_t)strlen(out)); return; }

    /* ---- the card ---- */
    case 0xFFAE5B1Cu: fio_open(v, 0); return;
    case 0xFFAE5B2Cu: fio_open(v, 1); return;
    case 0xFFAE5B3Cu: {
        char path[512]; gets_cam(v, R(0), s, sizeof s);
        settle_all(v);
        if (card_op(v)) return;
        R(0) = 0xFFFFFFFFu;
        if (card_ok(v) && !map_path(v, s, path, sizeof path) && !unlink(path)) R(0) = 0;
        if (v->odd) R(0) = !R(0);
        if (v->trace) vc_note(v, "remove %s -> %d", s, (int)R(0));
        block(v, T_SLEEP, io_cycles(v, 2048)); return; }
    case 0xFFAE5B54u: fio_read(v); return;
    case 0xFFAE5B60u: {
        vc_file *f = fio_h(v, R(0)); long p = (int32_t)R(1);
        if (!f) return;
        if (R(2) == 1) p += f->pos; else if (R(2) == 2) p += f->size;
        if (p < 0 || (f->wr && v->go_back == 1)) { ret(v, 0xFFFFFFFFu); return; }
        if (f->wr && v->go_back == 3) { ret(v, (uint32_t)p); return; }
        f->pos = p; v->c.cyc += 2000; ret(v, (uint32_t)p); return; }
    case 0xFFAE5B6Cu: fio_write(v); return;
    case 0xFFAE5B78u: {
        vc_file *f = fio_h(v, R(0));
        if (!f) return;
        settle_all(v);
        if (card_op(v)) return;
        if (v->trace) vc_note(v, "close %s (%ld bytes)", f->cam, f->size);
        if (f->wr && v->go_back == 2 && f->pos < f->size) { fflush(f->f); if (ftruncate(fileno(f->f), f->pos)) { } }
        fclose(f->f); f->used = 0; R(0) = 0;
        block(v, T_SLEEP, io_cycles(v, f->wr ? 4096 : 0)); return; }
    case 0xFFAE5B90u: {
        char path[512]; struct stat st; uint32_t out = R(1);
        gets_cam(v, R(0), s, sizeof s);
        settle_all(v);
        if (card_op(v)) return;
        R(0) = 0xFFFFFFFFu;
        if (!v->no_sizes && card_ok(v) && !map_path(v, s, path, sizeof path) && !stat(path, &st) && !S_ISDIR(st.st_mode)) {
            int i; long n = st.st_size;
            for (i = 0; i < VC_MAX_FILES; i++)     /* open and being written: */
                if (v->f[i].used && v->f[i].wr && !strcmp(v->f[i].path, path)) n = 0;
            cpu_poke32(&v->c, out, (uint32_t)n); R(0) = 0;
        }
        if (v->odd) R(0) = !R(0);
        block(v, T_SLEEP, io_cycles(v, 512)); return; }
    case 0xFFAE5D7Cu: {
        char path[512]; gets_cam(v, R(0), s, sizeof s);
        settle_all(v);
        if (card_op(v)) return;
        R(0) = 0xFFFFFFFFu;
        if (card_ok(v) && !map_path(v, s, path, sizeof path)) {
            if (!mkdir(path, 0777)) R(0) = 0;
            else if (errno == EEXIST) { died(v, "CreateDirectory of %s, which is there: nobody has tried that", s); return; }
        }
        block(v, T_SLEEP, io_cycles(v, 8192)); return; }
    case 0xFFAE5F8Cu: fio_find_first(v); return;
    case 0xFFAE6018u: fio_find_next(v); return;
    case 0xFFAE6070u: {
        int i = (int)((R(0) - FIND_AT) / 0x104);
        if (R(0) < FIND_AT || i >= 8 || !g_find[i].used) { died(v, "FindClose on a bad cookie 0x%08X", R(0)); return; }
        closedir(g_find[i].d); g_find[i].used = 0; ret(v, 0); return; }
    case 0xFFB4720Cu: ret(v, 0); return;     /* the wrong FindNext in ML's table */

    /* ---- screen and buttons ---- */
    case 0xFFB09E84u: case 0xFFB09EA8u: ret(v, 0); return;
    case 0xFFB0D9FCu: {                      /* DisplayImagePhysicalScreen, only the way Canon calls it */
        uint32_t a = R(0), sp = R(13);
        v->photo_calls++;
        if (!a || a & 1 || a >= VCAM_RAM_BYTES - 259200 || R(1) || R(2) || R(3) != 720 || cpu_peek32(&v->c, sp) != 240 || cpu_peek32(&v->c, sp + 4) || cpu_peek32(&v->c, sp + 8)) {
            died(v, "DisplayImagePhysicalScreen(0x%08X, %u, %u, %u...): not how Canon does it", a, R(1), R(2), R(3)); return; }
        if (v->layer_how == 1) { ret(v, 7); return; }
        cpu_poke32(&v->c, A_PHOTO, a); v->photo_next = a;
        ret(v, 0); return; }
    case 0xFFB0E070u:                        /* ... and it happens: at the next picture, for which it waits */
        if (v->layer_how == 3) { block(v, T_SUSP, FOREVER); return; }
        v->photo = v->photo_next; v->photo_on = 1;
        ret(v, 0);
        if (v->display_on) block(v, T_SLEEP, VCAM_HZ / 60);
        return;
    case 0xFF8190D0u: {
        uint32_t code = R(0), obj = R(1), arg = R(2);
        ret(v, 0); gui_post(v, 0, code, obj, arg); return; }
    case 0xFF81800Cu: { uint32_t code = R(0); if (R(2) != 0xFFFE1DC0u) v->buttons++; ret(v, 0); v->c.cyc += VCAM_HZ / 200;
        if (v->menu_hangs && code == 3 && R(2) == 0xFFFE1DC0u && !v->pressed) { vc_pull_battery(v, "the camera hangs, and the battery is taken out"); return; }
        canon_button(v, code); return; }
    case 0xFF818D98u: case 0xFF818B7Cu: case 0xFF818F70u: case 0xFFB167C0u: case 0xFF814618u:
        ret(v, 0); return;

    /* ---- properties ---- */
    case 0xFFAB3B88u: {
        vc_slave *sl = &v->sl[v->nsl]; uint32_t k;
        if (v->nsl == 8) { ret(v, 1); return; }
        sl->n = (int)(R(1) < 256 ? R(1) : 256);
        for (k = 0; k < (uint32_t)sl->n; k++) sl->list[k] = cpu_peek32(&v->c, R(0) + 4 * k);
        sl->handler = R(2); sl->priv = R(3); sl->token = ARG(4);
        v->nsl++;
        prop_queue(v, v->nsl - 1, 0);
        for (k = 0; k < (uint32_t)sl->n; k++)
            if (vc_prop_find(v, sl->list[k])) prop_queue(v, v->nsl - 1, sl->list[k]);
        ret(v, 0); return; }
    case 0xFFAB3CD4u: ret(v, 0); return;
    case 0xFFAB3D44u: {
        uint32_t id = R(0), buf = R(1), n = R(2), k, val[8];
        for (k = 0; k < 8; k++) val[k] = k * 4 < n ? cpu_peek32(&v->c, buf + 4 * k) : 0;
        if ((id >> 16) != 0x8002 && (id >> 16) != 0x8003 && (id >> 16) != 0x8005) {
            v->nvram_writes++;
            vc_note(v, "SETTING CHANGED: property 0x%08X = 0x%X (kept in the camera)", id, val[0]);
        } else vc_note(v, "property request 0x%08X = 0x%X", id, val[0]);
        if (id == 0x80030009u) {
            v->poweroff_prohibit = val[0] == 2 ? 1 : val[0] == 1 ? 0 : v->poweroff_prohibit;
            if ((val[0] == 3 || val[0] == 1) && !v->off && v->auto_off_s) v->auto_off_at = v->c.cyc + (uint64_t)v->auto_off_s * VCAM_HZ;
        }
        prop_store(v, id, val, (int)n);
        ret(v, 0); return; }

    /* ---- the rest ---- */
    case 0xFFB127B0u: gets_cam(v, R(0), s, sizeof s); vc_note(v, "call(\"%s\")", s); ret(v, 0); return;
    case 0xFFB58DE4u: ret(v, (uint32_t)(v->c.cyc / VCAM_TICK)); return;
    case 0xFFB35620u: case 0xFFB35634u: ret(v, 0); return;
    case 0xFFB112DCu: ret(v, 0); return;
    case 0xFF8B7E18u: case 0xFF8B7E30u:
        v->flash_writes++; vc_note(v, "BOOT SWITCH changed by Canon's routine"); ret(v, 0); return;
    case 0xFFFF8AE0u: {                      /* read_bootflag(0, buf) */
        int k; for (k = 0; k < 0x80; k++) cpu_poke8(&v->c, R(1) + (uint32_t)k, g_bootflags[k]);
        ret(v, 0); return; }
    case 0xFFFF89F0u: {                      /* write_bootflag(0, buf) */
        int k; for (k = 0; k < 0x80; k++) g_bootflags[k] = cpu_peek8(&v->c, R(1) + (uint32_t)k);
        v->flash_writes++; vc_note(v, "boot switches written: %02X%02X%02X%02X %02X%02X%02X%02X",
            g_bootflags[0], g_bootflags[1], g_bootflags[2], g_bootflags[3],
            g_bootflags[4], g_bootflags[5], g_bootflags[6], g_bootflags[7]);
        ret(v, 0); return; }
    case 0xFFFF4074u: vc_note(v, "card marked as a start-up card"); ret(v, 0); return;

    case 0xFF810000u: case 0xFF810054u:
        vc_note(v, "plain Canon firmware started");
        v->exits = 1; v->cur = -1; v->c.stop = CPU_STOP;
        return;

    default:
        if (pc >= 0xF8000000u && v->unknown_calls++ < 40)
            vc_note(v, "unknown Canon function 0x%08X(0x%X, 0x%X, 0x%X) from 0x%08X",
                    pc, R(0), R(1), R(2), R(14));
        ret(v, 0);
        return;
    }
}

/* ------------------------------------------------------------- the camera */

int vc_init(vcam *v, const cpu_timing *t)
{
    int i;
    memset(v, 0, sizeof *v);
    if (cpu_init(&v->c, t)) return -1;
    v->c.io_r = io_read; v->c.io_w = io_write; v->c.io_ctx = v; v->c.cp15_w = cp15_write_seen; v->c.may_write = may_write;
    v->cur = -1; v->card_in = 1;
    v->short_reads = 7; v->zero_reads = 23; v->lazy_write = 1 << 30;
    v->card_kbs = 6500; v->card_us = 400; v->card_free_kb = -1;
    v->menu_ms = 60;                    /* 50 to 70 on Soup Engine's 5D */
    v->photo_ms = 200;
    v->auto_off_at = FOREVER; v->rng = 12345;
    v->folder_number = 100; v->file_number = 0;
    v->start_at = 0x00800000u; v->least_stack = 99999;
    memset(g_bootflags, 0xFF, sizeof g_bootflags);
    memset(g_bootflags, 0, 4);
    for (i = 0; i < 8; i++) if (g_find[i].used) { closedir(g_find[i].d); g_find[i].used = 0; }
    {
        static const struct { uint32_t id, val; } p0[] = {
            {0x02010000, 100}, {0x02010002, 0}, {0x80020000, 4}, {0x8000002f, 0x04060000},
            {0x80030011, 0}, {0x80030004, 100}, {0x80030005, 250}, {0x80030006, 17},
            {0x80000020, 0x81}, {0x80000005, 0x78}, {0x80000006, 0x30}, {0x80000007, 0x48},
            {0x8000000d, 0}, {0x80000000, 2}, {0x80000003, 0}, {0x0202000b, 2},
            {0x80010001, 0}, {0x80010002, 0xFFFFFFFFu}, {0x02040000, 4},
        };
        size_t k;
        for (k = 0; k < sizeof p0 / sizeof *p0; k++) prop_store(v, p0[k].id, &p0[k].val, 4);
    }
    return 0;
}

void vc_free(vcam *v)
{
    int i;
    for (i = 0; i < VC_MAX_FILES; i++) if (v->f[i].used && v->f[i].f) fclose(v->f[i].f);
    cpu_free(&v->c);
}

int vc_load_boot(vcam *v, const char *path)
{
    FILE *f = fopen(path, "rb"); size_t n;
    if (!f) return -1;
    /* RAM holds rubbish at power-on, not zeros */
    { uint32_t a; for (a = 0; a < VCAM_RAM_BYTES; a += 4) { uint32_t x = rnd(v) * 2654435761u; memcpy(v->c.ram + a, &x, 4); } }
    n = fread(v->c.ram + (v->start_at & 0x0FFFFFFFu), 1, 0x180000, f);
    fclose(f);
    if (!n) return -1;
    v->c.r[15] = v->start_at;
    v->c.r[13] = 0x1900;
    v->c.mode = 0xD3;
    v->t[0].state = T_READY; v->t[0].prio = 0; v->t[0].wake = FOREVER;
    snprintf(v->t[0].name, sizeof v->t[0].name, "boot");
    v->t[0].stack_lo = 0; v->t[0].stack_hi = 0x50000000u;
    memcpy(v->t[0].r, v->c.r, sizeof v->c.r); v->t[0].cpsr = 0xD3;
    return 0;
}

static int pick(vcam *v)
{
    int i, best = -1;
    for (i = 0; i < VC_MAX_TASKS; i++)
        if (v->t[i].state == T_READY && (best < 0 || v->t[i].prio < v->t[best].prio)) best = i;
    /* the running task keeps the processor against others of its rank */
    if (v->cur >= 0 && best >= 0 && v->t[v->cur].state == T_READY
        && v->t[v->cur].prio <= v->t[best].prio) best = v->cur;
    return best;
}

void vc_run(vcam *v, uint64_t until)
{
    while (v->c.cyc < until && !v->crashed && !v->dead && !v->exits) {
        uint64_t next = until; int i, best;

        if (v->kernel_up && !v->booted_gui && v->c.cyc > v->kernel_at + VCAM_HZ / 4) {
            canon_startup(v);
            v->card_ready_at = v->c.cyc + VCAM_HZ / 5;
        }
        if (v->kernel_up && !v->booted_gui) {
            uint64_t t = v->kernel_at + VCAM_HZ / 4 + 1; if (t < next) next = t;
        }
        if (v->review_until && v->c.cyc >= v->review_until) {
            v->review_until = 0;
            if (!v->in_menu && !v->in_play) canon_display(v, 0);
        }
        while (v->booted_gui && v->nlate && v->c.cyc >= v->late[0].at) photo_done(v);
        if (v->nlate && v->late[0].at > v->c.cyc && v->late[0].at < next) next = v->late[0].at;
        if (v->menu_at && v->c.cyc >= v->menu_at) canon_menu_now(v);
        if (v->menu_at && v->menu_at < next) next = v->menu_at;
        /* its menu again, and the first time its colors too */
        for (i = 0; i < 3; i++) if (v->paint_at[i]) {
            if (v->c.cyc >= v->paint_at[i]) { v->paint_at[i] = 0; if (!i) canon_palette(v); canon_paint(v, v->canon_style); }
            else if (v->paint_at[i] < next) next = v->paint_at[i];
        }
        if (v->c.cyc >= v->auto_off_at) {
            v->auto_off_at = FOREVER;
            if (v->off) { vc_note(v, "off"); vc_pull_battery(v, "power gone after switch-off"); return; }
            if (!v->poweroff_prohibit) { vc_note(v, "auto power off"); vc_power_switch_off(v); }
            else v->auto_off_at = v->c.cyc + (uint64_t)v->auto_off_s * VCAM_HZ;
        }
        if (v->auto_off_at < next) next = v->auto_off_at;
        if (v->review_until && v->review_until < next) next = v->review_until;

        prop_pump(v);
        for (i = 0; i < VC_MAX_TASKS; i++) {
            vc_task *t = &v->t[i];
            if (t->state == T_FREE || t->state == T_READY || t->state == T_SUSP) continue;
            if (t->wake <= v->c.cyc) { t->state = T_READY; t->wake = FOREVER; }
            else if (t->wake < next) next = t->wake;
        }

        best = pick(v);
        if (best < 0) { if (next == FOREVER) next = until; v->c.cyc = next; continue; }
        if (best != v->cur) { ctx_save(v); ctx_load(v, best); }
        if (next <= v->c.cyc) next = v->c.cyc + 1;

        {
            uint64_t t0 = v->c.cyc; vc_task *t = &v->t[best];
            int why = cpu_run(&v->c, next);
            t->cpu += v->c.cyc - t0;
            if (v->c.r[13] < t->stack_min) t->stack_min = v->c.r[13];
            if (why == CPU_ROM) vc_hle(v, v->c.r[15]);
            else if (why == CPU_FAULT) died(v, "%s in task %s", v->c.fault, t->name);
        }
    }
}

/* ----------------------------------------------------------- screenshots */

static uint32_t crc32b(uint32_t c, const uint8_t *p, size_t n)
{
    c = ~c;
    while (n--) { int k; c ^= *p++; for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}

static void png_chunk(FILE *f, const char *ty, const uint8_t *d, uint32_t n)
{
    uint8_t h[8] = { (uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n,
                     (uint8_t)ty[0], (uint8_t)ty[1], (uint8_t)ty[2], (uint8_t)ty[3] };
    uint32_t c = crc32b(0, h + 4, 4);
    if (n) c = crc32b(c, d, n);
    fwrite(h, 1, 8, f); if (n) fwrite(d, 1, n, f);
    { uint8_t e[4] = { (uint8_t)(c >> 24), (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c }; fwrite(e, 1, 4, f); }
}

static int clip8(double x) { return x < 0 ? 0 : x > 255 ? 255 : (int)(x + 0.5); }

/* The overlay as the back screen shows it: 720x240 tall pixels, drawn here
 * at 960x720. Transparent pixels come out as a dark screen. */
int vc_screenshot(vcam *v, const char *path)
{
    enum { W = 960, H = 720 };
    static uint8_t raw[H * (W * 3 + 1)], z[H * (W * 3 + 1) + 65536];
    uint8_t rgb[16][3], hd[13]; FILE *f; int x, y, i; size_t n = sizeof raw, zp = 0, o;
    uint32_t a = 1, b = 0, vr = cpu_peek32(&v->c, A_VRAM) & 0x0FFFFFFFu;
    if (vr + 86400 > VCAM_RAM_BYTES) return -1;
    for (i = 0; i < 16; i++) {
        uint32_t w = v->pal_latched[i];
        /* Canon's own black is 16 and its white 235, as in video */
        double Y = (((w >> 16) & 255) - 16) * 255.0 / 219.0, U = (int8_t)(w >> 8) * 255.0 / 224.0, V = (int8_t)w * 255.0 / 224.0;
        rgb[i][0] = (uint8_t)clip8(Y + 1.402 * V);
        rgb[i][1] = (uint8_t)clip8(Y - 0.344 * U - 0.714 * V);
        rgb[i][2] = (uint8_t)clip8(Y + 1.772 * U);
        if (!(w >> 24)) { rgb[i][0] = rgb[i][1] = rgb[i][2] = 18; }
        if (!v->display_on) { rgb[i][0] = rgb[i][1] = rgb[i][2] = 6; }
    }
    for (y = 0; y < H; y++) {
        uint8_t *p = raw + y * (W * 3 + 1); const uint8_t *row = v->c.ram + vr + (y / 3) * 360;
        static uint8_t dot[720][3]; const uint8_t *ph = v->c.ram + (v->photo & (VCAM_RAM_BYTES - 1)) + (y / 3) * 1080;
        if (y % 3 == 0) for (x = 0; x < 720; x++) {
            int c = (x & 1) ? row[x >> 1] >> 4 : row[x >> 1] & 15;
            memcpy(dot[x], rgb[c], 3);
            if (!(v->pal_latched[c] >> 24) && v->display_on && v->photo_on && v->photo) {
                static const int at[4] = { 1, 3, 4, 5 }; const uint8_t *q = ph + x / 4 * 6;
                double Y = (q[at[x & 3]] - 16) * 255.0 / 219.0, U = (int8_t)q[0] * 255.0 / 224.0, V = (int8_t)q[2] * 255.0 / 224.0;
                dot[x][0] = (uint8_t)clip8(Y + 1.402 * V); dot[x][1] = (uint8_t)clip8(Y - 0.344 * U - 0.714 * V); dot[x][2] = (uint8_t)clip8(Y + 1.772 * U);
            }
        }
        *p++ = 0;
        for (x = 0; x < W; x++) {                 /* 3 overlay pixels to 4 */
            double sx = x * 0.75; int x0 = (int)sx; double w1 = sx + 0.75 - x0 - 1; int c0, c1, k;
            if (w1 < 0) w1 = 0;
            w1 /= 0.75;
            c0 = x0; c1 = x0 < 719 ? x0 + 1 : x0;
            for (k = 0; k < 3; k++) *p++ = (uint8_t)(dot[c0][k] * (1 - w1) + dot[c1][k] * w1 + .5);
        }
    }
    z[zp++] = 0x78; z[zp++] = 1;
    for (o = 0; o < n; ) {                        /* stored, not squeezed */
        size_t k = n - o > 65535 ? 65535 : n - o;
        z[zp++] = o + k == n; z[zp++] = (uint8_t)k; z[zp++] = (uint8_t)(k >> 8);
        z[zp++] = (uint8_t)~k; z[zp++] = (uint8_t)(~k >> 8);
        memcpy(z + zp, raw + o, k); zp += k; o += k;
    }
    for (o = 0; o < n; o++) { a = (a + raw[o]) % 65521; b = (b + a) % 65521; }
    z[zp++] = (uint8_t)(b >> 8); z[zp++] = (uint8_t)b; z[zp++] = (uint8_t)(a >> 8); z[zp++] = (uint8_t)a;
    f = fopen(path, "wb"); if (!f) return -1;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    memset(hd, 0, sizeof hd);
    hd[2] = W >> 8; hd[3] = W & 255; hd[6] = H >> 8; hd[7] = H & 255; hd[8] = 8; hd[9] = 2;
    png_chunk(f, "IHDR", hd, 13); png_chunk(f, "IDAT", z, (uint32_t)zp); png_chunk(f, "IEND", NULL, 0);
    fclose(f);
    return 0;
}
