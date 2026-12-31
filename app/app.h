/*
 * app.h - what the parts of Filmback's main program offer each other.
 *
 *     start.c     where it begins: tasks, buttons, Canon's events
 *     lib.c       text and numbers
 *     card.c      files
 *     state.c     settings and rolls, kept on the card
 *     rolls.c     which raws belong to which roll
 *     films.c     the film recipes on the card
 *     lab.c       develops rolls, and everything else that takes a while
 *     draw.c      letters, boxes, pictures
 *     can.c       film cartridges
 *     view.c      a photo over the whole screen, in sixteen colors
 *     layer.c     the same in all colors, on Canon's own layer for photos
 *     ui.c        the screen and its buttons
 *     screens/    one file for each screen
 *     report.c    the log, and the report for finding faults
 *
 * Three tasks: "FilmbackUI" draws and answers buttons and must never be kept
 * waiting; "FilmbackLab" does the slow things, below everything of Canon's;
 * "FilmbackCard" moves the lab's data, so that the card and the processor
 * work at the same time.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_APP_H
#define FB_APP_H

#include "../boot/starter.h"
#include "../engine/filmback.h"
#include "look.h"

#include <stdarg.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* the screen */
#define W 720                           /* narrow dots: 2.25 across is as much as 1 down */
#define H 240

/* ---- start.c */
extern fb_starter *boot;
extern volatile int going_off;          /* switched off, or falling asleep: leave the card alone */
int   false_alarm(void);                /* 1: it wasn't, and going_off is 0 again */
int   intact(void);                     /* 0: something has written over the program */
extern volatile int new_photos;         /* taken since the last look at the card */
extern volatile uint32_t last_photo;    /* now() of it                    */
uint32_t now(void);                     /* milliseconds                   */

/* ---- lib.c */
int   put(char *out, int room, const char *f, ...) __attribute__((format(printf, 3, 4)));   /* %s %d %u %x %c, widths, zeros */
int   put_list(char *out, int room, const char *f, va_list ap);
int   len(const char *s);
int   same(const char *a, const char *b);
int   compare(const char *a, const char *b);      /* by the alphabet, whatever the case: <0, 0, >0 */
void  copy(char *to, const char *s, int room);
uint32_t crc32(const void *p, uint32_t n);
void  cli_and(volatile uint32_t *v, uint32_t mask);     /* with interrupts off for a moment */
void  cli_or(volatile uint32_t *v, uint32_t mask);
/* the processor's data cache, a range at a time */
void  cache_clean(const void *p, uint32_t n);   /* what it holds goes to memory */
void  cache_drop(void *p, uint32_t n);          /* ... and is forgotten   */
void  cache_forget(void *p, uint32_t n);        /* forgotten without writing: only for whole lines */

/* ---- card.c */
int   card_read(const char *path, void *to, uint32_t room);      /* bytes read, -1: no such file, or trouble */
int   card_write(const char *path, const void *p, uint32_t n);   /* 1: it is on the card */
int   card_copy(const char *from, const char *to);               /* 1: the same     */
int   card_size(const char *path);                               /* -1: no such file */
int   card_peek(const char *path, void *to, uint32_t n);         /* 1: read exactly the first n bytes */
typedef int (*card_each)(void *ctx, const struct fio_file *f);   /* return 0 to stop */
int   card_list(const char *folder, card_each fn, void *ctx);    /* entries seen, -1: no such folder */
void  card_folder(const char *path);                             /* makes it, if it isn't there */
/* the engine's files */
typedef struct { int raw[2], print; uint32_t at[2]; int out_at; uint32_t waited, moved; } card_files;
void  card_io_start(void *files, fb_job *j);        /* for fb_io; ctx: the card_files */
void  card_io_finish(void *files, fb_job *j);
void  card_io_fresh(void *files, void *buf, uint32_t n);
int   card_open(card_files *f, const char *raw, const char *print);
void  card_close(card_files *f);
void  card_start(void);

/* ---- state.c */
#define FILE_NAME 25                    /* of a film: up to 24 letters    */
enum { ROLL_LOADED = 1, ROLL_WAITING, ROLL_DONE };
typedef struct {
    uint16_t number;                    /* 0: this slot is empty          */
    uint8_t  is, length;                /* ROLL_...; frames, 0: no limit  */
    int8_t   push;                      /* thirds of a stop               */
    char     film[FILE_NAME];           /* file name of its recipe        */
    uint16_t frames, prints, failed;
    uint32_t from, to;                  /* photos after from, up to and with to; see rolls.c */
    uint32_t done;                      /* developed up to here           */
    uint32_t seconds;                   /* it took                        */
} roll;
#define ROLLS 48

enum { PICTURE_OPENING, PICTURE_STARTING, PICTURE_OFF };     /* when Filmback opens, when the camera starts */
enum { PICTURE_FINE, PICTURE_TRYING, PICTURE_FAILED };
enum { LAYER_NEW, LAYER_TRYING, LAYER_FAILED, LAYER_WORKS };
enum { FULL_DEVELOPS, FULL_NOTHING, FULL_LIGHT, FULL_SCREEN };     /* light and screen, and then by itself; nothing; ... */
typedef struct {
    uint8_t quality;                    /* 0 finest, 1 smaller files      */
    uint8_t wb;                         /* 0 the camera's, 1 the film's   */
    uint8_t even;                       /* 1: even out the brightness     */
    uint8_t no_grain, no_glow;
    uint8_t menu_is_canon;              /* 1: MENU opens Canon's menu     */
    uint8_t beside;                     /* 1: prints go beside the raws   */
    uint8_t full;                       /* a roll is full: FULL_...       */
    uint8_t length;                     /* the last roll's                */
    int8_t  push;
    char    film[FILE_NAME];
    uint8_t detail;                     /* 1: a detailed log              */
    uint8_t seen;                       /* 1: the welcome has been read   */
    uint8_t awake;                      /* 1: no falling asleep while developing */
    uint8_t at_work;                    /* a roll is being developed. Still 1 after a start: it was cut off */
    uint8_t fault, fault_photo[4];      /* the last photo that couldn't be developed: why, and which */
    uint8_t no_thumb;                   /* 1: this camera doesn't take a thumbnail afterwards; see lab.c */
    uint8_t picture;                    /* when the start picture shows, PICTURE_... */
    uint8_t picture_went;               /* the start with it, PICTURE_... */
    uint8_t stayed;                     /* most frames developed in one go without falling asleep */
    uint8_t full_seen[2];               /* the number of the last full roll that somebody has been told of */
    uint8_t sheet;                      /* 1: a contact sheet before developing */
    uint8_t stamp;                      /* the date in the corner: 0 none, 1..3 which kind */
    uint8_t cut;                        /* how many times in a row developing was cut off */
    uint8_t layer;                      /* 1: large photos on Canon's own photo layer; see layer.c */
    uint8_t layer_went;                 /* LAYER_...                      */
    uint8_t spare[10];
} settings;

typedef struct {
    settings set;
    uint16_t next_number;
    uint32_t proven;                    /* the check of a version that has started well */
    roll     r[ROLLS];                  /* newest first                   */
} state;
extern state st;
void  state_load(void);
int   state_save(void);
int   roll_get(int number, roll *out);  /* a copy. 0: the loaded one. Returns 0 if there is none */
void  roll_put(const roll *r);          /* the copy, changed              */
int   roll_add(roll *r);                /* gives it a number. 0: the list is full of unfinished rolls */
int   rolls_that_are(int is);           /* how many                       */
int   roll_older(const roll *r, uint32_t key);        /* how many older ones have this photo too */

/* ---- marks.c: what the contact sheet says about a photo */
#define MARK_OUT 64                     /* no print of this one           */
#define MARK_MOST 6                     /* thirds of a stop, either way   */
int   mark_ev(uint32_t key);            /* lighter or darker, in thirds of a stop */
int   mark_out(uint32_t key);
void  mark_set(uint32_t key, int ev, int out);
void  marks_load(void);
void  marks_save(void);                 /* if there is something new      */

/* ---- rolls.c */
#define PHOTOS 9000
extern uint32_t photo[PHOTOS];          /* every raw on the card, in order */
extern int      photos;
extern volatile int looks;              /* how often the card has been read */
extern int      jpeg_only;              /* photos after the newest raw that are JPEG only */
void  rolls_look(void);                 /* reads the card's folders       */
int   photo_after(uint32_t key);        /* index of the first one after   */
void  photo_path(uint32_t key, char *out);          /* A:/DCIM/100EOS5D/IMG_0001.CR2 */
void  print_path(const roll *r, uint32_t key, int beside, char *out);
void  proof_path(const roll *r, uint32_t key, char *out);    /* its small copy for the screen */
void  photo_name(uint32_t key, char *out);          /* IMG_0001           */
int   photos_loose(uint32_t *from);     /* raws that are on no roll       */

/* ---- films.c */
#define FILMS 56
typedef struct {
    char    file[FILE_NAME], name[FB_NAME_MAX], maker[FB_NAME_MAX], desc[FB_DESC_MAX];
    char    words[FB_WORDS_MAX];
    uint8_t accent[3], accent2[3], accent3[3], label, kind, contrast, color, grain, glow, bw;
    uint16_t iso;
} film_card;
extern film_card film[FILMS];
extern int films;
void  films_load(void);
int   film_find(const char *file);      /* -1: not on the card            */
int   film_read(const char *file, fb_film *f, int *line);    /* FB_OK or what is wrong */

/* ---- lab.c */
enum { LAB_NONE, LAB_FILMS, LAB_LOOK, LAB_DEVELOP, LAB_REPORT, LAB_ROM, LAB_DELETE, LAB_KEEP, LAB_SHEET, LAB_VIEW };
typedef struct {
    volatile int  doing;                /* LAB_...                        */
    volatile int  hold;                 /* step aside for now             */
    volatile int  stop;                 /* finish early                   */
    volatile int  roll;                 /* the number of this one         */
    volatile int  frame, frames;        /* of this roll, from 1           */
    volatile int  total, total_done;    /* of all rolls                   */
    volatile int  row, rows;            /* of this frame                  */
    volatile int  picture;              /* goes up when the proof is a new one */
    volatile int  ms;                   /* for a frame, on average        */
    volatile int  prints, failed;       /* so far                         */
    volatile int  result;               /* FB_... of the last job         */
    volatile int  ended;                /* FB_... of the last developing  */
    volatile int  news;                 /* goes up whenever something changes */
    char name[13], film[FB_NAME_MAX], exposure[32], text[64];
    uint8_t accent[3], label;
} lab_view;
extern lab_view lab;
extern int lab_roll;                    /* LAB_DELETE: whose prints, 0 for every developed roll */
int   lab_may_sleep(void);              /* so much waits that the camera may fall asleep over it */
int   lab_by_itself(void);              /* may a full roll be developed without anybody asking? */
void  darkroom_go(void);                /* develop: the contact sheet first, if that is wanted */
void  darkroom_start(int at_once);      /* no contact sheet; 0: after a word, if the camera may fall asleep */
/* the contact sheet: the screen says what it wants, the lab makes it */
#define SHEET_ACROSS 4
#define SHEET (SHEET_ACROSS * 3)        /* frames on a page               */
#define THUMB_W 162
#define THUMB_H 48
#define THUMB_SIZE (THUMB_H * (THUMB_W / 2))
typedef struct {
    volatile int on;                    /* the screen is open, for the nth time */
    volatile int step, page;            /* which of the rolls, which of its pages */
    volatile int rolls;                 /* so many can be looked at; -1: not known yet, -2: no memory */
    volatile int ready;                 /* the step that the next lines are about, from 1 */
    volatile int number, first, count;  /* the roll, and its frames in photo[] */
    char file[FILE_NAME];               /* its film                       */
    volatile int made_page;             /* the page that made is about    */
    volatile uint32_t made, bad, again; /* a bit for each frame: there; no picture in the raw; to be done over */
} sheet_view;
extern sheet_view sheet;
/* a photo over the whole screen: the screen says which, the lab makes it */
#define VIEW_W 384                      /* what it is made from: as much as the little picture in a raw has */
#define VIEW_H 256
#define VIEW_SIZE (VIEW_W * VIEW_H * 3 / 2)
#define VIEW_ROWS 213                   /* what it covers of the screen's 240 */
typedef struct {
    uint8_t  yuv[VIEW_SIZE];      /* like the proof         */
    uint8_t  dots[VIEW_ROWS][W / 2];
    uint32_t colors[16];
    uint8_t  rgb[16][4];
    int16_t  light[16][4];
    uint8_t  near[32768], room[26 * 1024];
    uint8_t  thumbs[SHEET][THUMB_SIZE];         /* the contact sheet's    */
} viewer;
typedef struct {
    viewer *volatile v;                 /* NULL: no memory for it, or not yet */
    volatile int      on;               /* somebody looks, for the nth time */
    volatile uint32_t wish, key;        /* the nth picture that is wanted, and of which photo */
    volatile uint32_t made, of;         /* the one that is there, and of which; made 0: it is being changed */
    volatile uint32_t shown;            /* the screen has it              */
    volatile int      none;             /* there is no picture of that one */
    volatile int      failed;           /* there is no memory             */
    volatile int      full;             /* it is on Canon's layer, not in v->dots */
} big_view;
extern big_view big;
void  view_make(viewer *v, int w, int h);           /* view.c             */
/* layer.c: Canon's own layer for photos */
#define LAYER_SIZE (W * 3 / 2 * H)
int   layer_wanted(void);
int   layer_memory(void);
void  layer_make(viewer *v, int w, int h);
void  layer_free(void);
int   layer_show(void);
void  layer_back(void);
extern uint8_t  proof[];                /* the print as it appears        */
extern volatile int proof_rows;
#define PROOF_W 240
#define PROOF_H 160
void  lab_start(void);
void  lab_do(int what);
void  lab_wake(void);                   /* there is something new to look at */
int   lab_waiting(void);                /* frames there are to develop    */
int   lab_busy(void);                   /* developing right now           */
int   kept(void);                       /* is this version the one that the starter falls back on? */

/* ---- report.c */
void  note(const char *f, ...) __attribute__((format(printf, 1, 2)));   /* a line in the log */
void  log_save(void);
void  report_save(void);

/* ---- draw.c: everything goes to a page in memory first */
void  d_clear(int c);
void  d_box(int x, int y, int w, int h, int c);
void  d_round(int x, int y, int w, int h, int r, int c);     /* r: rows    */
void  d_frame(int x, int y, int w, int h, int c);            /* an outline */
int   d_text(int x, int y, int font, int c, const char *s);  /* y: the line the letters stand on; returns where it ends */
int   d_width(int font, const char *s);
void d_name(int x, int y, int room, const char *s);
void  d_right(int x, int y, int font, int c, const char *s);
void  d_center(int x, int y, int font, int c, const char *s);
int   d_wrap(int x, int y, int w, int font, int c, const char *s, int lines);   /* returns the next line's y */
void  d_icon(int x, int y, int icon, int c);                 /* top left  */
extern uint8_t accent_is[3];            /* what ACCENT looks like now */
void  d_accent(const uint8_t rgb[3]);  /* as it is, or lighter: black letters stand on it */
void  d_dot(int x, int y, int c);       /* anywhere, on the screen or not */
void  d_column(int x, int y, int n, const uint8_t *what, const uint8_t *dot);
void  d_color(int place, const uint8_t rgb[3]);              /* until the next d_clear() */
/* can.c: film cartridges */
enum { L_WHITE, L_LIGHT, L_DARK, L_BLACK, L_C1, L_C2, L_C3, L_REAL, L_TEXT = L_REAL, L_TEXT2 };    /* inks; the last two: black or white, whichever can be read on C1 or C2 */
enum { SOLID, CHECKERS, DASHES, STRIPES, TRIANGLE, ROUND };
enum { ITALIC = 1, BOLD = 2 };
#define CAN_BANDS 4
#define CAN_WORDS 7
typedef struct { int16_t from, to, top, end; uint8_t ink, is; } can_band;
typedef struct { int16_t a, low, size; uint8_t ink, how; const char *say; } can_words;
typedef struct { uint8_t base; can_band band[CAN_BANDS]; can_words words[CAN_WORDS]; } can_label;
extern const can_label labels[FB_LABELS];
int   can_text(const film_card *f, const char *s, char *t, int room);
int   can_ink(const can_label *l, int a, int v);
int   can_real_ink(const film_card *f, int ink);
int   can_letters(const char *s);
int   can_fit(const can_words *w, const char *t, int around, int tall, int *size);
int   can_width(int h);
int   can_lip(int h);
void  can_begin(const film_card *f);    /* a screen with cartridges; this one's color becomes ACCENT */
void  can_colors(const film_card *f);   /* keeps places for its colors */
int   d_can(int x, int y, int h, const film_card *f, int turn, int out);
int   can_base(int kind);               /* a color for film, in the palette */
void  d_film(int x, int y, int w, int h, int tongue, int kind);
void  d_can_small(int x, int y, int h, int color, int label);
void  can_flat(const film_card *f, uint8_t *px, int wide, int tall);    /* only for the Film Lab */
void  d_blend(int x, int y, int c, int much);   /* much: 1..3, 3 is all of it */
/* letters.c */
extern const uint16_t letter_at[95];
extern const uint8_t letter_lines[];
void  d_start(void);                    /* the start picture, in colors of its own */
void  d_show(int all);                  /* puts the page on the screen    */
void  d_look(const uint8_t **page, const uint32_t **colors);
/* the print in the darkroom */
#define PHOTO_W 480
#define PHOTO_H 142
void  d_photo_new(void);                /* the next one starts empty      */
void  d_photo_more(int rows);           /* so many rows of the proof are there */
void  d_photo(int x, int y);
/* the small ones on the contact sheet */
void  d_thumb_make(uint8_t *to, const uint8_t *yuv);        /* brightness, blue, red */
void  d_thumb(const uint8_t *from, int x, int y, int faint);
/* the one over the whole screen, but for the line below it */
void  d_view(const viewer *v, int faint);
void  d_glass(int faint);               /* what is below shows, there     */

/* ---- ui.c */
enum { K_NONE, K_PREV, K_NEXT, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_SET, K_BACK, K_INFO };
typedef struct {
    void (*enter)(void);                /* any of these may be NULL       */
    void (*draw)(void);
    void (*key)(int k);
    int  (*calm)(void);                 /* at least so many ms between two drawings that no button asked for */
    int  (*round)(void);                /* called all the time; 1: it has to be drawn again */
} screen;
extern volatile int ui_open;
extern int ui_opened;                   /* how many times                 */
extern int ui_alone;                    /* the last time, nobody had pressed a button */
void  ui_start(void);
void  ui_go(const screen *s);
void  ui_back(void);
void  ui_only(const screen *s);         /* forget how we got here         */
void  ui_redraw(void);
void  ui_soon(void);                    /* once more, as soon as it can: something moves */
void  ui_leave(void);                   /* back to taking pictures        */
void  ui_canon_menu(void);
int   ui_button(struct event *e);       /* these two run in Canon's button task */
int   ui_dial(int clicks);

/* ---- screens */
void  big_open(uint32_t key);           /* big.c: a photo over the whole screen */
void  big_ask(uint32_t key);            /* another one, or the same again */
void  big_close(void);
void  big_draw(int faint);              /* what there is of it, and an empty line below */
#define BIG_LINE 232                    /* the letters in that line stand on this */
extern const screen full, contact, home, shelf, load_film, darkroom, rolls_list, prints, setup, help, welcome;
extern int  shelf_for;                  /* the number of the roll that gets the film, or 0: a new one */
extern int  prints_of;                  /* the number of the roll to look at */
void  push_text(int push, char *t, int room);       /* +1 1/3 stops */

#endif
