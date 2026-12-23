/*
 * cpu.h - the processor of the virtual 5D: an ARM946E-S.
 *
 * It runs the same bytes that go on the card. Besides the instructions it
 * models the three things that have caught people out on this camera:
 *
 *   - the data cache holds real data. A buffer that Canon's card driver fills
 *     behind the cache's back reads back stale here, as it does on the body.
 *   - 0x1xxxxxxx is the same memory as 0x0xxxxxxx with the cache bypassed.
 *   - an unaligned word access stops the program instead of being fixed up.
 *
 * Time is counted in processor cycles: pipeline interlocks from the ARM9E-S
 * manual, cache misses and the write buffer from the figures in cpu_timing.
 * The memory figures are estimates. Nobody has published this camera's, so
 * the numbers are good for comparing two programs, and only roughly good for
 * seconds.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef VCAM_CPU_H
#define VCAM_CPU_H

#include <stdint.h>
#include <stddef.h>

#define VCAM_RAM_BYTES   (64u << 20)
#define VCAM_ALIAS       0x10000000u

typedef struct {
    int line_fill;       /* cycles from a miss to the line being usable    */
    int unc_read;        /* one uncached word read                         */
    int wr_first;        /* first word of a write burst on the bus         */
    int wr_seq;          /* each following word                            */
    int wr_depth;        /* cycles of queued writes the buffer can hold    */
    int icache_kb;
    int dcache_kb;
} cpu_timing;

extern const cpu_timing cpu_timing_default;

typedef struct {
    uint32_t tag;        /* line address, or 1 when empty (never aligned)  */
    uint8_t  dirty;
    uint8_t  data[32];
} cpu_dline;

typedef struct cpu cpu;

typedef uint32_t (*cpu_io_r)(void *ctx, uint32_t addr, int size);
typedef void     (*cpu_io_w)(void *ctx, uint32_t addr, uint32_t v, int size);

/* Why cpu_run came back. */
enum {
    CPU_BUDGET = 0,      /* the cycle budget ran out                        */
    CPU_ROM,             /* the program jumped into Canon's ROM             */
    CPU_FAULT,           /* undefined instruction, unaligned access, wild   */
    CPU_STOP             /* cpu->stop was set by a callback                 */
};

struct cpu {
    uint32_t r[16];      /* r[15] is the next instruction to run            */
    uint32_t n, z, c, v; /* flags, 0 or 1; z holds "is zero"                */
    uint32_t q;
    uint32_t mode;       /* low byte of CPSR: I, F, T and the mode bits     */
    uint32_t spsr;

    uint64_t cyc;        /* cycles since power-on                           */
    uint64_t insns;
    uint64_t ready[16];  /* when each register's value can be used          */
    uint64_t wb_time;    /* when the write buffer will be empty             */
    uint32_t wb_next;    /* address that would continue the last burst      */

    uint8_t  *ram;       /* VCAM_RAM_BYTES                                  */
    uint8_t  tcm[4096];  /* data TCM at 0x40000000                          */

    cpu_dline *dc;       /* data cache lines, 4 ways per set                */
    uint32_t *ic;        /* instruction cache tags                          */
    int      dc_sets, ic_sets;
    uint8_t  *dc_rr, *ic_rr;
    uint32_t ic_last;
    uint64_t dc_miss, ic_miss, dc_wb, unc_reads;

    uint32_t cp15[16][16][8];
    cpu_timing t;

    cpu_io_r io_r;
    cpu_io_w io_w;
    void     *io_ctx;
    /* told of every write to a system register; may be NULL */
    void     (*cp15_w)(void *ctx, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t v);

    uint32_t keep_lo, keep_hi;           /* RAM that nobody may write to     */
    /* Asked about every write unless it is NULL: 0 stops the program. When it
     * says yes, it may leave the range that the yes is good for in may[]. */
    int      (*may_write)(void *ctx, uint32_t a, uint32_t pc);
    struct { uint32_t lo, n; } may[2];

    int      stop;
    char     fault[160];

    /* profile: cycles spent at each instruction of one address range */
    uint64_t *prof;
    uint32_t prof_lo, prof_hi;
    uint32_t *miss_map;  /* data cache misses, by line of RAM; or NULL      */
};

int  cpu_init(cpu *c, const cpu_timing *t);
void cpu_free(cpu *c);
int  cpu_run(cpu *c, uint64_t until);

/* Memory as the program sees it (through the cache), without taking time. */
uint32_t cpu_peek32(cpu *c, uint32_t a);
uint16_t cpu_peek16(cpu *c, uint32_t a);
uint8_t  cpu_peek8(cpu *c, uint32_t a);
void     cpu_poke32(cpu *c, uint32_t a, uint32_t v);
void     cpu_poke16(cpu *c, uint32_t a, uint16_t v);
void     cpu_poke8(cpu *c, uint32_t a, uint8_t v);

/* Memory as the card's DMA sees it: straight to RAM, behind the cache. */
uint8_t *cpu_dma(cpu *c, uint32_t a, uint32_t n);

void cpu_clean_range(cpu *c, uint32_t a, uint32_t n, int invalidate);
void cpu_clean_all(cpu *c, int invalidate);

uint32_t cpu_cpsr(const cpu *c);
void     cpu_set_cpsr(cpu *c, uint32_t v);

#endif
