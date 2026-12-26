/*
 * vcam.h - a virtual Canon EOS 5D, firmware 1.1.1.
 *
 * The processor (cpu.c) runs the real start-up file and program. Everything
 * they call in Canon's ROM is acted out here (canon.c): tasks, semaphores,
 * message queues, the card, the overlay, the buttons, and the properties
 * Canon broadcasts. No Canon code is involved or needed.
 *
 * The card is a folder on this computer. Canon's documented bad habits are
 * switched on by default, because a program has to survive them:
 *
 *   - reads come back short, or say "nothing yet"
 *   - reads arrive behind the data cache, and nothing invalidates it
 *   - a write returns before the last bytes have left the buffer
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef VCAM_H
#define VCAM_H

#include "cpu.h"

#include <stdint.h>
#include <stdio.h>

#define VCAM_HZ        133000000ull      /* what one port's author measured */
#define VCAM_TICK      (VCAM_HZ / 100)   /* Canon runs a 100 Hz clock       */

#define VC_MAX_TASKS   48
#define VC_MAX_OBJS    64
#define VC_MAX_FILES   16
#define VC_QLEN        32

enum { T_FREE = 0, T_READY, T_SLEEP, T_SEM, T_QUEUE, T_SUSP };

typedef struct {
    int      state, prio, id;
    char     name[24];
    uint32_t r[16], cpsr;
    uint32_t stack_lo, stack_hi, stack_min;
    uint64_t wake;                       /* cycle it wakes; ~0 = never      */
    int      obj;                        /* semaphore or queue waited on    */
    uint32_t out;                        /* where a queue message goes      */
    uint64_t cpu;                        /* cycles used                     */
    int      prop;                       /* 1 = delivers property changes   */
    int      ours;                       /* made by the program, not Canon  */
    int      waiting_prop;
} vc_task;

typedef struct {
    int      used, is_queue, count;
    uint32_t addr;                       /* the handle: a struct in RAM     */
    uint32_t msg[VC_QLEN];
    int      head;
    char     name[24];
} vc_obj;

typedef struct {
    int      used, wr;
    FILE     *f;
    char     path[512];                  /* on this computer                */
    char     cam[128];                   /* as the camera named it          */
    long     pos, size;
    uint32_t lazy_buf, lazy_n;           /* tail of a write still in flight */
    long     lazy_pos;
} vc_file;

typedef struct {
    uint32_t handler, priv, token;
    int      n;
    uint32_t list[256];
} vc_slave;

typedef struct { uint32_t id; int len; uint32_t v[8]; } vc_prop;

typedef struct {
    uint64_t at;
    char     line[256];
} vc_action;

typedef struct vcam {
    cpu      c;
    vc_task  t[VC_MAX_TASKS];
    int      cur;                        /* running task, or -1             */
    int      next_id;
    vc_obj   o[VC_MAX_OBJS];
    vc_file  f[VC_MAX_FILES];
    vc_slave sl[8];
    int      nsl;
    vc_prop  p[64];
    int      np;
    struct { int slave; uint32_t id; } pq[256];
    int      pq_head, pq_tail;

    char     card[400];
    int      card_in;
    uint64_t card_ready_at;

    /* bad habits, each 0 or 1 unless noted */
    int      short_reads;                /* 1 in N reads is cut short       */
    int      zero_reads;                 /* 1 in N reads returns nothing    */
    int      lazy_write;                 /* bytes captured late             */
    int      dma_invalidates;            /* 1 = the kind camera             */
    int      dma_cleans;
    int      card_kbs;                   /* transfer speed                  */
    int      card_us;                    /* cost of one card call           */
    long     card_free_kb;               /* room left, -1 = plenty          */
    int      fail_open, fail_write;      /* the Nth from now fails          */
    int      cut_at_op;                  /* pull the battery at this card op*/
    int      cut_partial;                /* files keep what was written     */
    int      go_back;                    /* writing again at the top of a file: 0 works, 1 is refused, 2 cuts off the rest, 3 goes to the end */
    int      odd;                        /* where nobody knows what a function returns, the other possible answer */
    uint32_t rng;

    /* Canon's side of the screen */
    int      display_on, in_menu, in_play, booted_gui;
    uint32_t pal[16], pal_latched[16];
    int      pal_writes;
    uint64_t auto_off_at;
    int      auto_off_s;
    int      poweroff_prohibit;
    int      review_s;
    uint64_t review_until;
    int      canon_paints;
    int      menu_ms;                    /* how long its menu takes to open and to close */
    uint64_t half_until;                 /* the shutter button is half down: MENU does nothing */
    int      menu_hangs;                 /* the camera hangs when its menu opens and nobody has pressed a button yet */
    int      no_sizes;                   /* asking for a file's size says nothing */
    int      menu_sticks, stuck;         /* ... or the menu opens, and then no button does anything any more */
    uint64_t menu_at; int menu_to;       /* it is about to open or close    */
    uint64_t paint_at[3];                /* and draws itself bit by bit     */
    /* the layer for photos below it: what a real one does when a program uses it, nobody knows */
    int      layer_how;                  /* 0 it works, and Canon had a photo there; 1 refuses; 2 works, there was none; 3 never comes back */
    uint32_t photo, photo_next;          /* where the photo is that it shows, and will show */
    int      photo_on, photo_calls;

    /* what happened */
    uint64_t t0_dev;
    long     card_reads, card_writes, card_ops;
    uint64_t bytes_read, bytes_written;
    long     nvram_writes;               /* property changes that persist   */
    long     flash_writes;
    long     unknown_calls;
    int      crashed, dead, off;         /* dead = battery out              */
    char     why[200];
    int      trace;
    FILE     *log;

    int      file_number, folder_number;
    int      photo_ms;                   /* from the shutter to when Canon tells everybody, and shows the photo */
    struct { uint64_t at; uint32_t folder, number; } late[64]; int nlate;
    vc_action act[512];
    int      nact, iact;

    /* boot trace: every ROM call up to the first task, for comparing */
    FILE     *boot_trace;
    uint32_t boot_last;
    int      heap_used_kb;               /* Canon's own share of the pool   */
    int      heap_most_kb;               /* 0: as much as there is          */
    int      canon_style;                /* what it painted last            */
    int      gui_ours;                   /* Canon's button task was replaced */
    int      buttons;                    /* presses that reached Canon      */
    int      pressed;                    /* by a person                     */
    int      adobe;                      /* files are called _MG_ instead   */
    struct { uint32_t a, n, want; } heap[256];     /* want: what was asked for; 0: Canon's own */
    int      nheap;
    uint32_t brk;                        /* malloc() region                 */
    uint32_t init_entry;                 /* Canon's own init task           */
    int      kernel_up;
    uint64_t kernel_at;
    char     outdir[400];
    int      exits;                      /* Canon's own start-up was called */
    int      off_ms;                     /* from switching off to dark; 0: 1 s */
    uint32_t start_at;                   /* where AUTOEXEC.BIN is put, and run */
    int      least_stack;                /* bytes left to the program's tasks that have ended */
    int      leds;
} vcam;

int  vc_init(vcam *v, const cpu_timing *t);
void vc_free(vcam *v);
int  vc_load_boot(vcam *v, const char *autoexec);
void vc_run(vcam *v, uint64_t until);

/* Buttons and dials, as the 5D's GUI task receives them. */
int  vc_button(const char *name);
void vc_press(vcam *v, int code);
int  vc_shoot(vcam *v, const char *cr2, const char *jpg);
void vc_half_press(vcam *v, int ms);
void vc_power_switch_off(vcam *v);
void vc_pull_battery(vcam *v, const char *why);
int  vc_painted_over(vcam *v);
int  vc_heap_kb(vcam *v);
int  vc_layer(vcam *v);                   /* whose photo is on it: 0 nobody's, 1 Canon's, 2 the program's */
int  vc_screenshot(vcam *v, const char *png);
int  vc_stack_left(vcam *v, int task);
void vc_hle(vcam *v, uint32_t pc);
void vc_prop_set(vcam *v, uint32_t id, uint32_t val);
const vc_prop *vc_prop_find(const vcam *v, uint32_t id);
double vc_seconds(const vcam *v);
void vc_note(vcam *v, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#endif
