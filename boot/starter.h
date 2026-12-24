/*
 * starter.h - what the starter and the main program know of each other.
 *
 * The starter (AUTOEXEC.BIN) is small and meant never to change. The main
 * program (FILMBACK.BIN) is everything you see; it can be replaced at will.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_STARTER_H
#define FB_STARTER_H

#include "canon.h"

#define STARTER_VERSION 3

#define STARTER_AT    0x00980000u       /* 16 KB for the starter          */
#define MAIN_AT       0x00984000u       /* the main program, up to        */
#define MAIN_END      0x00A00000u

#define STARTER_MAGIC 0x31534246u       /* "FBS1" */
#define MAIN_MAGIC    0x314D4246u       /* "FBM1" */
#define GUARD_MAGIC   0x31474246u       /* "FBG1" */

#define DIR           "A:/FILMBACK"
#define MAIN_FILE     DIR "/FILMBACK.BIN"
#define PREVIOUS_FILE DIR "/PREVIOUS.BIN"
#define GUARD_FILE    DIR "/START.DAT"
#define TRACE_FILE    DIR "/START.TXT"

/* Why the main program wasn't started: the blue light blinks so many times,
 * then again, three times in all. docs/troubleshooting.md has the list. */
enum { NO_MEMORY = 2, NO_FILE, BAD_FILE, NO_NOTE, LAST_FAILED, TRASH_HELD, NOT_WELL, NO_BUTTONS };

enum {                                  /* how this start came about      */
    START_NORMAL,
    START_AFTER_FAIL,                   /* the one before was plain Canon, */
                                        /* because the one before that failed */
    START_PREVIOUS                      /* running the previous version   */
};

typedef struct {
    uint32_t magic;
    uint32_t version;                   /* STARTER_VERSION                */
    uint32_t how;
    /* The main program fills these in. They run inside Canon's button task
     * and must be quick: take a note and leave.
     *   button: a button event; return 1 to keep it from Canon
     *   dial:   the rear dial turned this many clicks; the same
     *   off:    the camera is switching off */
    int  (*volatile button)(struct event *e);
    int  (*volatile dial)(int clicks);
    void (*volatile off)(void);
    /* Set to 1 once the main program is up and well. */
    volatile uint32_t well;
    uint32_t main_check;                /* of the version that is running */
    uint32_t presses;                   /* seen so far                    */
    /* Counted up by the main program whenever the card has done something,
     * so that a slow card, or one with thousands of photos, doesn't look
     * like a start that hangs. */
    volatile uint32_t pulse;
} fb_starter;

typedef struct {                        /* the first 64 bytes of the main file */
    uint32_t magic, at, size;           /* size: of the file, with this   */
    uint32_t check;                     /* CRC-32 of what follows this    */
    void   (*entry)(fb_starter *s);
    uint32_t bss, bss_end;
    char     version[24];
    uint32_t fixed_end;                 /* nothing before this ever changes; 0: unknown */
    uint32_t unused[2];
} fb_main;

/* START.DAT: which version was being started, and which one is known to
 * have failed, by their CRC. No file: neither. */
typedef struct { uint32_t magic, starting, failed, spare; } fb_guard;

#endif
