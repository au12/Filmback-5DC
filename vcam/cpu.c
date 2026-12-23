/*
 * cpu.c - ARM946E-S interpreter with a data-carrying cache and a cycle count.
 * See cpu.h for what it models and what it only estimates.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "cpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * 4 KB of data cache is what the known-good 5D start-up code cleans (4 ways
 * of 32 lines). The bus figures assume SDRAM behind a bus at half the core
 * clock: about seven bus cycles to the first word and one per word after.
 */
const cpu_timing cpu_timing_default = {
    .line_fill = 28, .unc_read = 18, .wr_first = 10, .wr_seq = 2,
    .wr_depth = 40, .icache_kb = 8, .dcache_kb = 4
};

#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

#define RAM_MASK (VCAM_RAM_BYTES - 1)

int cpu_init(cpu *c, const cpu_timing *t)
{
    int i;
    memset(c, 0, sizeof *c);
    c->t = t ? *t : cpu_timing_default;
    c->ram = calloc(1, VCAM_RAM_BYTES);
    c->dc_sets = c->t.dcache_kb * 1024 / 32 / 4;
    c->ic_sets = c->t.icache_kb * 1024 / 32 / 4;
    c->dc = calloc((size_t)c->dc_sets * 4, sizeof *c->dc);
    c->ic = calloc((size_t)c->ic_sets * 4, sizeof *c->ic);
    c->dc_rr = calloc((size_t)c->dc_sets, 1);
    c->ic_rr = calloc((size_t)c->ic_sets, 1);
    if (!c->ram || !c->dc || !c->ic || !c->dc_rr || !c->ic_rr) return -1;
    for (i = 0; i < c->dc_sets * 4; i++) c->dc[i].tag = 1;
    for (i = 0; i < c->ic_sets * 4; i++) c->ic[i] = 1;
    c->mode = 0xD3;                         /* supervisor, IRQ and FIQ off */
    c->ic_last = 1;
    return 0;
}

void cpu_free(cpu *c)
{
    free(c->ram); free(c->dc); free(c->ic);
    free(c->dc_rr); free(c->ic_rr); free(c->prof);
    memset(c, 0, sizeof *c);
}

static int fault(cpu *c, const char *what, uint32_t a, uint32_t pc)
{
    if (!c->fault[0])
        snprintf(c->fault, sizeof c->fault, "%s 0x%08X at pc 0x%08X (lr 0x%08X)",
                 what, a, pc, c->r[14]);
    c->stop = CPU_FAULT;
    return 0;
}

/* ------------------------------------------------------------------ bus */

static inline uint32_t ram_r32(const cpu *c, uint32_t a)
{
    uint32_t v; memcpy(&v, c->ram + (a & RAM_MASK), 4); return v;
}

static void wb_push(cpu *c, uint32_t a, int words)
{
    uint64_t base = c->wb_time > c->cyc ? c->wb_time : c->cyc;
    int cost = (a == c->wb_next ? c->t.wr_seq : c->t.wr_first)
             + (words - 1) * c->t.wr_seq;
    c->wb_time = base + (uint64_t)cost;
    c->wb_next = a + (uint32_t)words * 4;
    if (c->wb_time > c->cyc + (uint64_t)c->t.wr_depth)
        c->cyc = c->wb_time - (uint64_t)c->t.wr_depth;
}

static cpu_dline *dc_find(cpu *c, uint32_t a)
{
    uint32_t tag = a & ~31u;
    cpu_dline *s = c->dc + ((a >> 5) & (uint32_t)(c->dc_sets - 1)) * 4;
    if (s[0].tag == tag) return &s[0];
    if (s[1].tag == tag) return &s[1];
    if (s[2].tag == tag) return &s[2];
    if (s[3].tag == tag) return &s[3];
    return NULL;
}

static void dc_evict(cpu *c, cpu_dline *l, int timed)
{
    if (l->tag != 1 && l->dirty) {
        memcpy(c->ram + (l->tag & RAM_MASK), l->data, 32);
        if (timed) { wb_push(c, l->tag, 8); c->dc_wb++; }
    }
    l->dirty = 0;
}

static cpu_dline *dc_fill(cpu *c, uint32_t a)
{
    uint32_t set = (a >> 5) & (uint32_t)(c->dc_sets - 1);
    cpu_dline *l = c->dc + set * 4 + c->dc_rr[set];
    c->dc_rr[set] = (uint8_t)((c->dc_rr[set] + 1) & 3);
    dc_evict(c, l, 1);
    /* a line fill waits for the writes already queued */
    if (c->wb_time > c->cyc) c->cyc = c->wb_time;
    c->cyc += (uint64_t)c->t.line_fill;
    c->dc_miss++;
    if (UNLIKELY(c->miss_map != NULL)) c->miss_map[(a & RAM_MASK) >> 5]++;
    l->tag = a & ~31u;
    memcpy(l->data, c->ram + (l->tag & RAM_MASK), 32);
    return l;
}

static uint32_t bus_read(cpu *c, uint32_t a, int size)
{
    uint32_t v = 0;
    if ((a & ~0x0FFFFFFFu) == VCAM_ALIAS) {
        if (c->wb_time > c->cyc) c->cyc = c->wb_time;
        c->cyc += (uint64_t)c->t.unc_read;
        c->unc_reads++;
        memcpy(&v, c->ram + (a & RAM_MASK), (size_t)size);
        return v;
    }
    if ((a & 0xFFFFF000u) == 0x40000000u) {
        memcpy(&v, c->tcm + (a & 0xFFF), (size_t)size);
        return v;
    }
    c->cyc += (uint64_t)c->t.unc_read;
    return c->io_r ? c->io_r(c->io_ctx, a, size) : 0;
}

static void bus_write(cpu *c, uint32_t a, uint32_t v, int size)
{
    if ((a & ~0x0FFFFFFFu) == VCAM_ALIAS) {
        wb_push(c, a & ~3u, 1);
        memcpy(c->ram + (a & RAM_MASK), &v, (size_t)size);
        return;
    }
    if ((a & 0xFFFFF000u) == 0x40000000u) {
        memcpy(c->tcm + (a & 0xFFF), &v, (size_t)size);
        return;
    }
    wb_push(c, a & ~3u, 1);
    if (c->io_w) c->io_w(c->io_ctx, a, v, size);
}

static inline uint32_t ld(cpu *c, uint32_t a, int size, uint32_t pc)
{
    if (UNLIKELY(a & (uint32_t)(size - 1))) return (uint32_t)fault(c, "unaligned read", a, pc);
    if (LIKELY(a < VCAM_RAM_BYTES)) {
        cpu_dline *l = dc_find(c, a);
        uint32_t v = 0;
        if (UNLIKELY(!l)) l = dc_fill(c, a);
        if (size == 4) { memcpy(&v, l->data + (a & 28), 4); return v; }
        if (size == 2) { uint16_t h; memcpy(&h, l->data + (a & 30), 2); return h; }
        return l->data[a & 31];
    }
    if (a < VCAM_ALIAS) return (uint32_t)fault(c, "read past the end of RAM", a, pc);
    return bus_read(c, a, size);
}

static inline void st(cpu *c, uint32_t a, uint32_t v, int size, uint32_t pc)
{
    if (UNLIKELY(a & (uint32_t)(size - 1))) { fault(c, "unaligned write", a, pc); return; }
    if (UNLIKELY((a & 0x0FFFFFFFu) - c->keep_lo < c->keep_hi - c->keep_lo) && a >> 28 <= 1) { fault(c, "the program writes over itself at", a, pc); return; }
    if (c->may_write) {
        uint32_t m = a >> 28 <= 1 ? a & 0x0FFFFFFFu : a;
        if (UNLIKELY(m - c->may[0].lo >= c->may[0].n && m - c->may[1].lo >= c->may[1].n) && !c->may_write(c->io_ctx, m, pc)) {
            fault(c, "a write where the program has no business, at", a, pc); return;
        }
    }
    if (LIKELY(a < VCAM_RAM_BYTES)) {
        cpu_dline *l = dc_find(c, a);
        if (l) {
            memcpy(l->data + (a & 31), &v, (size_t)size);
            l->dirty = 1;
        } else {                              /* no allocate on write */
            memcpy(c->ram + a, &v, (size_t)size);
            wb_push(c, a & ~3u, 1);
        }
        return;
    }
    if (a < VCAM_ALIAS) { fault(c, "write past the end of RAM", a, pc); return; }
    bus_write(c, a, v, size);
}

uint32_t cpu_peek32(cpu *c, uint32_t a)
{
    uint32_t v = 0; int i;
    for (i = 0; i < 4; i++) v |= (uint32_t)cpu_peek8(c, a + (uint32_t)i) << (8 * i);
    return v;
}
uint16_t cpu_peek16(cpu *c, uint32_t a)
{
    return (uint16_t)(cpu_peek8(c, a) | (cpu_peek8(c, a + 1) << 8));
}
uint8_t cpu_peek8(cpu *c, uint32_t a)
{
    if (a < VCAM_RAM_BYTES) {
        cpu_dline *l = dc_find(c, a);
        return l ? l->data[a & 31] : c->ram[a];
    }
    if ((a & ~0x0FFFFFFFu) == VCAM_ALIAS) return c->ram[a & RAM_MASK];
    if ((a & 0xFFFFF000u) == 0x40000000u) return c->tcm[a & 0xFFF];
    return c->io_r ? (uint8_t)c->io_r(c->io_ctx, a, 1) : 0;
}
void cpu_poke8(cpu *c, uint32_t a, uint8_t v)
{
    if (a < VCAM_RAM_BYTES) {
        cpu_dline *l = dc_find(c, a);
        if (l) { l->data[a & 31] = v; l->dirty = 1; } else c->ram[a] = v;
    } else if ((a & ~0x0FFFFFFFu) == VCAM_ALIAS) c->ram[a & RAM_MASK] = v;
    else if ((a & 0xFFFFF000u) == 0x40000000u) c->tcm[a & 0xFFF] = v;
}
void cpu_poke32(cpu *c, uint32_t a, uint32_t v)
{
    int i; for (i = 0; i < 4; i++) cpu_poke8(c, a + (uint32_t)i, (uint8_t)(v >> (8 * i)));
}
void cpu_poke16(cpu *c, uint32_t a, uint16_t v)
{
    cpu_poke8(c, a, (uint8_t)v); cpu_poke8(c, a + 1, (uint8_t)(v >> 8));
}

uint8_t *cpu_dma(cpu *c, uint32_t a, uint32_t n)
{
    uint32_t p = a & 0x0FFFFFFFu;
    if ((a >> 28) > 1 || p >= VCAM_RAM_BYTES || n > VCAM_RAM_BYTES - p) return NULL;
    return c->ram + p;
}

void cpu_clean_range(cpu *c, uint32_t a, uint32_t n, int invalidate)
{
    uint32_t p, e;
    if ((a >> 28) != 0 || !n) return;
    for (p = a & ~31u, e = a + n; p < e; p += 32) {
        cpu_dline *l = dc_find(c, p);
        if (l) { dc_evict(c, l, 0); if (invalidate) l->tag = 1; }
    }
}

void cpu_clean_all(cpu *c, int invalidate)
{
    int i;
    for (i = 0; i < c->dc_sets * 4; i++) {
        dc_evict(c, &c->dc[i], 0);
        if (invalidate) c->dc[i].tag = 1;
    }
}

/* --------------------------------------------------------------- status */

uint32_t cpu_cpsr(const cpu *c)
{
    return (c->n << 31) | (c->z << 30) | (c->c << 29) | (c->v << 28)
         | (c->q << 27) | c->mode;
}

void cpu_set_cpsr(cpu *c, uint32_t v)
{
    c->n = v >> 31; c->z = (v >> 30) & 1; c->c = (v >> 29) & 1;
    c->v = (v >> 28) & 1; c->q = (v >> 27) & 1; c->mode = v & 0xFF;
}

static int cond_ok(const cpu *c, uint32_t cond)
{
    switch (cond) {
    case 0:  return (int)c->z;
    case 1:  return !c->z;
    case 2:  return (int)c->c;
    case 3:  return !c->c;
    case 4:  return (int)c->n;
    case 5:  return !c->n;
    case 6:  return (int)c->v;
    case 7:  return !c->v;
    case 8:  return c->c && !c->z;
    case 9:  return !c->c || c->z;
    case 10: return c->n == c->v;
    case 11: return c->n != c->v;
    case 12: return !c->z && c->n == c->v;
    case 13: return c->z || c->n != c->v;
    default: return 1;
    }
}

/* ----------------------------------------------------------------- CP15 */

static void cp15_write(cpu *c, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t v)
{
    c->cp15[crn][crm][op2] = v;
    if (c->cp15_w) c->cp15_w(c->io_ctx, crn, crm, op2, v);
    if (crn == 7) {
        int i;
        switch (crm * 16 + op2) {
        case 5 * 16 + 0: case 7 * 16 + 0:
            for (i = 0; i < c->ic_sets * 4; i++) c->ic[i] = 1;
            c->ic_last = 1;
            if (crm == 7)
                for (i = 0; i < c->dc_sets * 4; i++) { c->dc[i].tag = 1; c->dc[i].dirty = 0; }
            break;
        case 6 * 16 + 0:
            for (i = 0; i < c->dc_sets * 4; i++) { c->dc[i].tag = 1; c->dc[i].dirty = 0; }
            break;
        case 6 * 16 + 1: {
            cpu_dline *l = v < VCAM_RAM_BYTES ? dc_find(c, v) : NULL;
            if (l) { l->tag = 1; l->dirty = 0; }
            break;
        }
        case 10 * 16 + 1: case 14 * 16 + 1: {
            cpu_dline *l = v < VCAM_RAM_BYTES ? dc_find(c, v) : NULL;
            if (l) { dc_evict(c, l, 1); if (crm == 14) l->tag = 1; }
            break;
        }
        case 10 * 16 + 2: case 14 * 16 + 2: {
            uint32_t set = (v >> 5) & (uint32_t)(c->dc_sets - 1);
            cpu_dline *l = &c->dc[set * 4 + (v >> 30)];
            dc_evict(c, l, 1);
            if (crm == 14) l->tag = 1;
            break;
        }
        case 10 * 16 + 4:
            if (c->wb_time > c->cyc) c->cyc = c->wb_time;
            break;
        default: break;
        }
    }
}

static uint32_t cp15_read(cpu *c, uint32_t crn, uint32_t crm, uint32_t op2)
{
    if (crn == 0 && crm == 0) {
        if (op2 == 1) {                       /* cache type */
            uint32_t d = 0, i = 0, k;
            for (k = (uint32_t)c->t.dcache_kb; k > 1; k >>= 1) d++;
            for (k = (uint32_t)c->t.icache_kb; k > 1; k >>= 1) i++;
            return 0x0F000000u | ((d + 1) << 18) | (2u << 15) | (2u << 12)
                 | ((i + 1) << 6) | (2u << 3) | 2u;
        }
        return op2 == 2 ? 0x000C00C0u : 0x41059461u;   /* TCM size, main ID */
    }
    return c->cp15[crn][crm][op2];
}

/* --------------------------------------------------------- the decoder */

enum {
    I_UND = 0, I_DPI, I_DPR, I_DPS, I_MUL, I_MULL, I_SMUL, I_QADD, I_CLZ,
    I_BX, I_MRS, I_MSR, I_SWP, I_LDST, I_LDSTH, I_LDM, I_B, I_CP, I_SWI, I_BKPT
};

static uint8_t g_dec[4096];

static void dec_init(void)
{
    uint32_t k;
    if (g_dec[0]) return;
    for (k = 0; k < 4096; k++) {
        uint32_t hi = k >> 4, lo = k & 15, op = I_UND;
        if (hi < 0x20) {
            if (lo == 9) {
                if (hi < 4) op = I_MUL;
                else if (hi >= 8 && hi < 16) op = I_MULL;
                else if (hi == 0x10 || hi == 0x14) op = I_SWP;
            } else if ((lo & 9) == 9) {
                op = I_LDSTH;                 /* halfword, signed, double */
            } else if ((hi & 0x19) == 0x10) { /* the miscellaneous space  */
                if (lo == 0) op = (hi & 2) ? I_MSR : I_MRS;
                else if (lo == 1) op = hi == 0x12 ? I_BX : hi == 0x16 ? I_CLZ : I_UND;
                else if (lo == 3 && hi == 0x12) op = I_BX;
                else if (lo == 5) op = I_QADD;
                else if (lo == 7 && hi == 0x12) op = I_BKPT;
                else if (lo & 8) op = I_SMUL;
            } else {
                op = (lo & 1) ? I_DPS : I_DPR;
            }
        } else if (hi < 0x40) {
            if (hi == 0x32 || hi == 0x36) op = I_MSR;
            else if (hi == 0x30 || hi == 0x34) op = I_UND;
            else op = I_DPI;
        } else if (hi < 0x80) {
            op = (hi >= 0x60 && (lo & 1)) ? I_UND : I_LDST;
        } else if (hi < 0xA0) op = I_LDM;
        else if (hi < 0xC0) op = I_B;
        else if (hi >= 0xE0 && hi < 0xF0) op = I_CP;
        else if (hi >= 0xF0) op = I_SWI;
        g_dec[k] = (uint8_t)op;
    }
}

#define USE(i)  do { if (c->ready[i] > c->cyc) c->cyc = c->ready[i]; } while (0)

static inline uint32_t reg(cpu *c, uint32_t i, uint32_t pc)
{
    if (UNLIKELY(i == 15)) return pc + 8;
    USE(i);
    return c->r[i];
}

/* The barrel shifter with an immediate amount. *co is the carry out. */
static inline uint32_t shift_imm(cpu *c, uint32_t v, uint32_t ty, uint32_t n, uint32_t *co)
{
    switch (ty) {
    case 0:
        if (!n) { *co = c->c; return v; }
        *co = (v >> (32 - n)) & 1; return v << n;
    case 1:
        if (!n) { *co = v >> 31; return 0; }
        *co = (v >> (n - 1)) & 1; return v >> n;
    case 2:
        if (!n) { *co = v >> 31; return (uint32_t)((int32_t)v >> 31); }
        *co = (v >> (n - 1)) & 1; return (uint32_t)((int32_t)v >> n);
    default:
        if (!n) { *co = v & 1; return (c->c << 31) | (v >> 1); }
        *co = (v >> (n - 1)) & 1; return (v >> n) | (v << (32 - n));
    }
}

static inline uint32_t shift_reg(cpu *c, uint32_t v, uint32_t ty, uint32_t n, uint32_t *co)
{
    n &= 0xFF;
    if (!n) { *co = c->c; return v; }
    switch (ty) {
    case 0:
        if (n < 32) { *co = (v >> (32 - n)) & 1; return v << n; }
        *co = n == 32 ? (v & 1) : 0; return 0;
    case 1:
        if (n < 32) { *co = (v >> (n - 1)) & 1; return v >> n; }
        *co = n == 32 ? (v >> 31) : 0; return 0;
    case 2:
        if (n < 32) { *co = (v >> (n - 1)) & 1; return (uint32_t)((int32_t)v >> n); }
        *co = v >> 31; return (uint32_t)((int32_t)v >> 31);
    default:
        n &= 31;
        if (!n) { *co = v >> 31; return v; }
        *co = (v >> (n - 1)) & 1; return (v >> n) | (v << (32 - n));
    }
}

static inline int32_t sat32(cpu *c, int64_t v)
{
    if (v > INT32_MAX) { c->q = 1; return INT32_MAX; }
    if (v < INT32_MIN) { c->q = 1; return INT32_MIN; }
    return (int32_t)v;
}

/* A new value in a register, usable `lat` cycles after this instruction. */
#define SET(i, val, lat) do { c->r[i] = (val); c->ready[i] = c->cyc + (uint64_t)(lat); } while (0)

int cpu_run(cpu *c, uint64_t until)
{
    dec_init();
    c->stop = 0;

    while (c->cyc < until) {
        uint32_t pc = c->r[15], in, cond, op;
        uint64_t t0 = c->cyc;

        if (UNLIKELY(pc >= VCAM_RAM_BYTES)) {
            if (pc >= 0xF0000000u) return CPU_ROM;
            if ((pc & ~0x0FFFFFFFu) == VCAM_ALIAS && (pc & 0x0FFFFFFFu) < VCAM_RAM_BYTES) {
                c->cyc += (uint64_t)c->t.unc_read;       /* running uncached */
            } else {
                fault(c, "jump outside memory to", pc, pc);
                return CPU_FAULT;
            }
        } else if ((pc ^ c->ic_last) & ~31u) {
            uint32_t tag = pc & ~31u;
            uint32_t set = (pc >> 5) & (uint32_t)(c->ic_sets - 1);
            uint32_t *s = c->ic + set * 4;
            c->ic_last = tag;
            if (s[0] != tag && s[1] != tag && s[2] != tag && s[3] != tag) {
                s[c->ic_rr[set]] = tag;
                c->ic_rr[set] = (uint8_t)((c->ic_rr[set] + 1) & 3);
                c->cyc += (uint64_t)c->t.line_fill;
                c->ic_miss++;
            }
        }
        if (UNLIKELY(pc & 3)) { fault(c, "Thumb or unaligned jump to", pc, pc); return CPU_FAULT; }

        in = ram_r32(c, pc);
        c->r[15] = pc + 4;
        c->insns++;
        cond = in >> 28;

        if (UNLIKELY(cond != 14)) {
            if (cond == 15) {
                /* PLD does nothing on this core; BLX <imm> would be Thumb */
                if ((in & 0x0D70F000u) == 0x0550F000u) { c->cyc++; goto done; }
                fault(c, "unconditional-space instruction", in, pc);
                return CPU_FAULT;
            }
            if (!cond_ok(c, cond)) { c->cyc++; goto done; }
        }

        op = g_dec[((in >> 16) & 0xFF0) | ((in >> 4) & 15)];
        switch (op) {

        case I_DPI: case I_DPR: case I_DPS: {
            uint32_t opc = (in >> 21) & 15, s = (in >> 20) & 1;
            uint32_t rn = (in >> 16) & 15, rd = (in >> 12) & 15;
            uint32_t a = 0, b, r, co, extra = 0;

            if (op == I_DPI) {
                uint32_t rot = (in >> 7) & 30;
                b = in & 0xFF;
                if (rot) { b = (b >> rot) | (b << (32 - rot)); co = b >> 31; }
                else co = c->c;
            } else if (op == I_DPR) {
                b = shift_imm(c, reg(c, in & 15, pc), (in >> 5) & 3, (in >> 7) & 31, &co);
            } else {
                uint32_t rm = in & 15, rs = (in >> 8) & 15;
                uint32_t v = rm == 15 ? pc + 12 : reg(c, rm, pc);
                b = shift_reg(c, v, (in >> 5) & 3, reg(c, rs, pc), &co);
                extra = 1;
            }
            if (opc != 13 && opc != 15) {
                a = reg(c, rn, pc);
                if (rn == 15 && op == I_DPS) a += 4;
            }
            c->cyc += 1 + extra;

            switch (opc) {
            case 0:  r = a & b; break;
            case 1:  r = a ^ b; break;
            case 2:  r = a - b; if (s) { co = a >= b; c->v = ((a ^ b) & (a ^ r)) >> 31; } break;
            case 3:  r = b - a; if (s) { co = b >= a; c->v = ((a ^ b) & (b ^ r)) >> 31; } break;
            case 4:  r = a + b; if (s) { co = r < a; c->v = (~(a ^ b) & (a ^ r)) >> 31; } break;
            case 5: {
                uint64_t t = (uint64_t)a + b + c->c; r = (uint32_t)t;
                if (s) { co = (uint32_t)(t >> 32); c->v = (~(a ^ b) & (a ^ r)) >> 31; }
                break; }
            case 6: {
                uint64_t t = (uint64_t)a - b - (1 - c->c); r = (uint32_t)t;
                if (s) { co = (t >> 32) ? 0 : 1; c->v = ((a ^ b) & (a ^ r)) >> 31; }
                break; }
            case 7: {
                uint64_t t = (uint64_t)b - a - (1 - c->c); r = (uint32_t)t;
                if (s) { co = (t >> 32) ? 0 : 1; c->v = ((a ^ b) & (b ^ r)) >> 31; }
                break; }
            case 8:  r = a & b; break;
            case 9:  r = a ^ b; break;
            case 10: r = a - b; co = a >= b; c->v = ((a ^ b) & (a ^ r)) >> 31; break;
            case 11: r = a + b; co = r < a; c->v = (~(a ^ b) & (a ^ r)) >> 31; break;
            case 12: r = a | b; break;
            case 13: r = b; break;
            case 14: r = a & ~b; break;
            default: r = ~b; break;
            }
            if (s) {
                if (rd == 15 && (opc < 8 || opc > 11)) {
                    cpu_set_cpsr(c, c->spsr);     /* exception return */
                } else {
                    c->n = r >> 31; c->z = r == 0; c->c = co;
                }
            }
            if (opc < 8 || opc > 11) {
                if (rd == 15) { c->r[15] = r & ~3u; c->cyc += 2; if (r & 1) c->r[15] = r; }
                else SET(rd, r, 0);
            }
            break;
        }

        case I_MUL: {
            uint32_t rd = (in >> 16) & 15, rn = (in >> 12) & 15;
            uint32_t r = reg(c, in & 15, pc) * reg(c, (in >> 8) & 15, pc);
            if (in & (1u << 21)) r += reg(c, rn, pc);
            c->cyc += 2;
            if (in & (1u << 20)) { c->n = r >> 31; c->z = r == 0; c->cyc += 2; SET(rd, r, 0); }
            else SET(rd, r, 1);
            break;
        }

        case I_MULL: {
            uint32_t hi = (in >> 16) & 15, lo = (in >> 12) & 15;
            uint32_t a = reg(c, in & 15, pc), b = reg(c, (in >> 8) & 15, pc);
            uint64_t r = (in & (1u << 22))
                       ? (uint64_t)((int64_t)(int32_t)a * (int32_t)b)
                       : (uint64_t)a * b;
            if (in & (1u << 21))
                r += ((uint64_t)reg(c, hi, pc) << 32) | reg(c, lo, pc);
            c->cyc += 3;
            if (in & (1u << 20)) { c->n = (uint32_t)(r >> 63); c->z = r == 0; c->cyc += 2; }
            SET(lo, (uint32_t)r, 1);
            SET(hi, (uint32_t)(r >> 32), 1);
            break;
        }

        case I_SMUL: {
            uint32_t k = (in >> 21) & 3, rd = (in >> 16) & 15, rn = (in >> 12) & 15;
            uint32_t a = reg(c, in & 15, pc), b = reg(c, (in >> 8) & 15, pc);
            int32_t y = (in & 0x40) ? (int32_t)b >> 16 : (int16_t)b;
            if (k == 1) {                         /* SMLAW, SMULW */
                int32_t r = (int32_t)(((int64_t)(int32_t)a * y) >> 16);
                c->cyc += 1;
                if (!(in & 0x20)) {
                    int64_t t = (int64_t)r + (int32_t)reg(c, rn, pc);
                    if (t != (int32_t)t) c->q = 1;
                    r = (int32_t)t;
                }
                SET(rd, (uint32_t)r, 1);
            } else {
                int32_t x = (in & 0x20) ? (int32_t)a >> 16 : (int16_t)a;
                int32_t p = x * y;
                if (k == 2) {                     /* SMLAL<x><y> */
                    uint64_t acc = ((uint64_t)reg(c, rd, pc) << 32) | reg(c, rn, pc);
                    acc += (uint64_t)(int64_t)p;
                    c->cyc += 2;
                    SET(rn, (uint32_t)acc, 1);
                    SET(rd, (uint32_t)(acc >> 32), 1);
                } else {
                    c->cyc += 1;
                    if (k == 0) {                 /* SMLA<x><y> */
                        /* the accumulator is needed a cycle later than the
                         * operands, so a chain of these does not stall */
                        int64_t t;
                        if (rn != 15 && c->ready[rn] > c->cyc) c->cyc = c->ready[rn];
                        t = (int64_t)p + (int32_t)(rn == 15 ? pc + 8 : c->r[rn]);
                        if (t != (int32_t)t) c->q = 1;
                        p = (int32_t)t;
                    }
                    SET(rd, (uint32_t)p, 1);
                }
            }
            break;
        }

        case I_QADD: {
            uint32_t rd = (in >> 12) & 15, k = (in >> 21) & 3;
            int32_t a = (int32_t)reg(c, in & 15, pc);
            int32_t b = (int32_t)reg(c, (in >> 16) & 15, pc);
            c->cyc += 1;
            if (k & 2) b = sat32(c, (int64_t)b * 2);
            a = (k & 1) ? sat32(c, (int64_t)a - b) : sat32(c, (int64_t)a + b);
            SET(rd, (uint32_t)a, 1);
            break;
        }

        case I_CLZ: {
            uint32_t v = reg(c, in & 15, pc);
            c->cyc += 1;
            SET((in >> 12) & 15, v ? (uint32_t)__builtin_clz(v) : 32u, 0);
            break;
        }

        case I_BX: {
            uint32_t t = reg(c, in & 15, pc);
            if (in & 0x20) c->r[14] = pc + 4;
            c->r[15] = t;
            c->cyc += 3;
            if ((t & 1) && t < 0xF0000000u) { fault(c, "switch to Thumb at", t, pc); return CPU_FAULT; }
            c->r[15] &= ~1u;
            break;
        }

        case I_MRS:
            c->cyc += 1;
            SET((in >> 12) & 15, (in & (1u << 22)) ? c->spsr : cpu_cpsr(c), 1);
            break;

        case I_MSR: {
            uint32_t v, m = 0;
            if (in & (1u << 25)) {
                uint32_t rot = (in >> 7) & 30;
                v = in & 0xFF; if (rot) v = (v >> rot) | (v << (32 - rot));
            } else v = reg(c, in & 15, pc);
            if (in & (1u << 16)) m |= 0x000000FFu;
            if (in & (1u << 19)) m |= 0xFF000000u;
            c->cyc += (in & (1u << 16)) ? 3 : 1;
            if (in & (1u << 22)) c->spsr = (c->spsr & ~m) | (v & m);
            else cpu_set_cpsr(c, (cpu_cpsr(c) & ~m) | (v & m));
            break;
        }

        case I_SWP: {
            uint32_t a = reg(c, (in >> 16) & 15, pc), v = reg(c, in & 15, pc), o;
            int sz = (in & (1u << 22)) ? 1 : 4;
            c->cyc += 2;
            o = ld(c, a, sz, pc);
            st(c, a, v, sz, pc);
            SET((in >> 12) & 15, o, 1);
            break;
        }

        case I_LDST: {
            uint32_t rn = (in >> 16) & 15, rd = (in >> 12) & 15;
            uint32_t base = reg(c, rn, pc), off, a, co;
            uint32_t pre = in & (1u << 24), wb = in & (1u << 21);
            int byte = (in & (1u << 22)) != 0;
            off = (in & (1u << 25))
                ? shift_imm(c, reg(c, in & 15, pc), (in >> 5) & 3, (in >> 7) & 31, &co)
                : (in & 0xFFF);
            if (!(in & (1u << 23))) off = 0u - off;
            a = pre ? base + off : base;
            c->cyc += 1;
            if (in & (1u << 20)) {
                uint32_t v = ld(c, a, byte ? 1 : 4, pc);
                if (!pre || wb) SET(rn, base + off, 0);
                if (rd == 15) { c->r[15] = v & ~3u; c->cyc += 4; if (v & 1) { fault(c, "switch to Thumb at", v, pc); } }
                else SET(rd, v, byte ? 2 : 1);
            } else {
                uint32_t v = rd == 15 ? pc + 12 : reg(c, rd, pc);
                st(c, a, v, byte ? 1 : 4, pc);
                if (!pre || wb) SET(rn, base + off, 0);
            }
            break;
        }

        case I_LDSTH: {
            uint32_t rn = (in >> 16) & 15, rd = (in >> 12) & 15, sh = (in >> 5) & 3;
            uint32_t base = reg(c, rn, pc), off, a;
            uint32_t pre = in & (1u << 24), wb = in & (1u << 21), L = in & (1u << 20);
            off = (in & (1u << 22)) ? (((in >> 4) & 0xF0) | (in & 15)) : reg(c, in & 15, pc);
            if (!(in & (1u << 23))) off = 0u - off;
            a = pre ? base + off : base;
            if (!L && sh >= 2) {                  /* LDRD, STRD */
                /* The architecture wants an even word here. Soup Engine's
                 * program gets away with an odd one on the camera; that is
                 * nothing to rely on. */
                if (a & 7) { fault(c, "double word at an odd address", a, pc); return CPU_FAULT; }
                c->cyc += 2;
                if (sh == 2) {
                    uint32_t v0 = ld(c, a, 4, pc), v1 = ld(c, a + 4, 4, pc);
                    if (!pre || wb) SET(rn, base + off, 0);
                    SET(rd, v0, 0); SET(rd + 1, v1, 1);
                } else {
                    uint32_t v0 = reg(c, rd, pc), v1 = reg(c, rd + 1, pc);
                    st(c, a, v0, 4, pc); st(c, a + 4, v1, 4, pc);
                    if (!pre || wb) SET(rn, base + off, 0);
                }
            } else {
                c->cyc += 1;
                if (L) {
                    uint32_t v;
                    if (sh == 1) v = ld(c, a, 2, pc);
                    else if (sh == 2) v = (uint32_t)(int32_t)(int8_t)ld(c, a, 1, pc);
                    else v = (uint32_t)(int32_t)(int16_t)ld(c, a, 2, pc);
                    if (!pre || wb) SET(rn, base + off, 0);
                    SET(rd, v, 2);
                } else {
                    uint32_t v = reg(c, rd, pc);
                    st(c, a, v, 2, pc);
                    if (!pre || wb) SET(rn, base + off, 0);
                }
            }
            break;
        }

        case I_LDM: {
            uint32_t rn = (in >> 16) & 15, list = in & 0xFFFF;
            uint32_t base = reg(c, rn, pc), a, nbase;
            int n = __builtin_popcount(list), i, k = 0;
            if (in & (1u << 22)) {
                fault(c, "LDM/STM with ^", in, pc);
                return CPU_FAULT;
            }
            if (in & (1u << 23)) { a = base + ((in & (1u << 24)) ? 4 : 0); nbase = base + 4u * (uint32_t)n; }
            else { nbase = base - 4u * (uint32_t)n; a = nbase + ((in & (1u << 24)) ? 0 : 4); }
            if (a & 3) { fault(c, "unaligned LDM/STM", a, pc); return CPU_FAULT; }
            if (in & (1u << 20)) {
                uint32_t npc = 0; int haspc = 0;
                uint64_t t_first = c->cyc;
                if (in & (1u << 21)) SET(rn, nbase, 0);
                for (i = 0; i < 16; i++) {
                    if (!(list & (1u << i))) continue;
                    {
                        uint32_t v = ld(c, a, 4, pc);
                        a += 4; k++; c->cyc++;
                        if (i == 15) { npc = v; haspc = 1; }
                        else SET(i, v, k == n ? 1 : 0);
                    }
                }
                if (n == 1 && c->cyc < t_first + 2) c->cyc++;
                if (haspc) {
                    c->r[15] = npc & ~3u; c->cyc += 4;
                    if (npc & 1) { fault(c, "switch to Thumb at", npc, pc); return CPU_FAULT; }
                }
            } else {
                uint64_t t_first = c->cyc;
                for (i = 0; i < 16; i++) {
                    if (!(list & (1u << i))) continue;
                    st(c, a, i == 15 ? pc + 12 : reg(c, (uint32_t)i, pc), 4, pc);
                    a += 4; c->cyc++;
                }
                if (n == 1 && c->cyc < t_first + 2) c->cyc++;
                if (in & (1u << 21)) SET(rn, nbase, 0);
            }
            break;
        }

        case I_B: {
            int32_t off = (int32_t)(in << 8) >> 6;
            if (in & (1u << 24)) c->r[14] = pc + 4;
            c->r[15] = pc + 8 + (uint32_t)off;
            c->cyc += 3;
            break;
        }

        case I_CP: {
            uint32_t rd = (in >> 12) & 15, cp = (in >> 8) & 15;
            uint32_t crn = (in >> 16) & 15, crm = in & 15, op2 = (in >> 5) & 7;
            if (cp != 15 || !(in & 0x10)) { fault(c, "coprocessor instruction", in, pc); return CPU_FAULT; }
            c->cyc += 2;
            if (in & (1u << 20)) SET(rd, cp15_read(c, crn, crm, op2), 1);
            else cp15_write(c, crn, crm, op2, reg(c, rd, pc));
            break;
        }

        case I_BKPT:
            fault(c, "breakpoint", in, pc);
            return CPU_FAULT;

        default:
            fault(c, "undefined instruction", in, pc);
            return CPU_FAULT;
        }
done:
        if (UNLIKELY(c->prof != NULL) && pc >= c->prof_lo && pc < c->prof_hi)
            c->prof[(pc - c->prof_lo) >> 2] += c->cyc - t0;
        if (UNLIKELY(c->stop)) return c->stop;
    }
    return CPU_BUDGET;
}
