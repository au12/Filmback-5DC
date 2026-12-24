/*
 * canon.h - the parts of Canon's firmware 1.1.1 for the EOS 5D that
 * Filmback calls or looks at.
 *
 * The names follow Magic Lantern's, which found nearly all of them; the
 * addresses are in canon.S. docs/canon-5d.md says where each one comes from
 * and what is known about its habits.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#ifndef FB_CANON_H
#define FB_CANON_H

#include <stdint.h>
#include <stddef.h>

#define MEM(a)   (*(volatile uint32_t *)(a))
#define UNCACHED 0x10000000u            /* the same memory past the cache */

/* ---- tasks ---- */
void     msleep(int ms);
int      task_create(const char *name, uint32_t prio, uint32_t stack, void *entry, void *arg);
uint32_t QueryTaskByName(const char *name);     /* 25: no such task */
void     DeleteTask(uint32_t task);
uint32_t tickGet(void);                 /* hundredths of a second         */

/* What a task gets for its stack. Magic Lantern's 2012 build never asked for
 * more at once while the camera starts, and Soup Engine develops on half. */
#define STACK    0x2000
/* Canon's system may start a task with its stack at an odd word; the compiler
 * counts on an even one. TASK(run) makes run_begins, for a run that never
 * returns. */
#define TASK(run) __attribute__((naked)) static void run##_begins(void) \
    { __asm__ ("bic sp, sp, #7\n\tb " #run); }

struct semaphore;
struct semaphore *create_named_semaphore(const char *name, int count);
int      take_semaphore(struct semaphore *s, int ms);   /* 0 ms: for ever; returns 0 when taken */
int      give_semaphore(struct semaphore *s);

struct msg_queue;
struct msg_queue *msg_queue_create(const char *name, int len);
int      msg_queue_post(struct msg_queue *q, uint32_t msg);
int      msg_queue_receive(struct msg_queue *q, void *out, int ms);

/* ---- memory ---- */
void    *AllocateMemory(uint32_t n);
void     FreeMemory(void *p);
int      GetMemoryInformation(uint32_t *total, uint32_t *free);

/* ---- the card. Paths are like A:/DCIM/... Handles are -1 on failure. */
int      FIO_OpenFile(const char *path, uint32_t mode);
int      FIO_CreateFile(const char *path);
int      FIO_ReadFile(int h, void *buf, uint32_t n);
int      FIO_WriteFile(int h, const void *buf, uint32_t n);
int      FIO_SeekFile(int h, int32_t off, int whence);
int      FIO_CloseFile(int h);
int      FIO_RemoveFile(const char *path);
int      FIO_GetFileSize(const char *path, uint32_t *size);     /* leaves size alone if there is no such file */
int      FIO_CreateDirectory(const char *path);
struct fio_file { uint16_t mode, pad; uint32_t size, time; char name[32]; uint8_t more[64]; };
void    *FIO_FindFirstEx(const char *path, struct fio_file *f); /* a small number: nothing there */
int      FIO_FindNextEx(void *d, struct fio_file *f);           /* 0 while there is more */
void     FIO_FindClose(void *d);

/* ---- buttons and screen ---- */
struct event { uint32_t type; int32_t param; uint32_t obj, arg; };
#define FAKE_BUTTON 0xFFFE1DC0u         /* marks a press we made up       */
void     GUI_Control(int button, uint32_t obj, uint32_t arg, uint32_t unknown);
void     gui_massive_event_loop(int32_t param, uint32_t obj, uint32_t arg);
void     gui_massive_event_loop2(int32_t param, uint32_t obj, uint32_t arg);
void     GUI_ChangeMode(int32_t param);
void     other_gui_post_event(int32_t param, uint32_t obj, uint32_t arg);
void     unknown_gui_function(uint32_t a, int32_t param);
int      bindGUISwitchCBR(int a, int b, int c, int d);

enum { B_DIAL_UP = 0, B_DIAL_DOWN = 1, B_SET = 2, B_MENU = 3, B_INFO = 4, B_JUMP = 5, B_PLAY = 6,
       B_TRASH = 7, B_ZOOM_IN = 8, B_ZOOM_OUT = 0xA, B_PRINT = 0xC, B_RELEASE = 0xE, B_UP = 0xF,
       B_UP_RIGHT = 0x10, B_UP_LEFT = 0x11, B_RIGHT = 0x12, B_LEFT = 0x13, B_DOWN_RIGHT = 0x14,
       B_DOWN_LEFT = 0x15, B_DOWN = 0x16 };

void     BmpDDev_take(void);           /* around changes to the palette   */
void     BmpDDev_give(void);

#define GUI_QUEUE     0x0001271Cu
#define GUI_SEM       0x00012720u
#define GUI_CBR       0x0000F654u       /* what Canon calls for the rear dial */
#define DISPLAY_IS_ON MEM(0x0000FCA0u)
#define BITMAP_READY  MEM(0x0000F3A8u)
#define OVERLAY       MEM(0x00029328u)  /* 720 x 240, 4 bits a pixel      */
#define PALETTE_COPY(i) MEM(0x00029380u + 12u * (i) + 8u)  /* Canon's own idea of it */
#define PALETTE_REG(i)  MEM(0xC0F14080u + 4u * (i))
#define PALETTE_LATCH   MEM(0xC0F14078u)

#define LED_BLUE      MEM(0xC02200F0u)
#define LED_CARD      MEM(0xC02200A0u)
#define LED_ON        0x46u
#define LED_OFF       0x44u

/* ---- settings and events, which Canon calls properties ---- */
int      prop_register_slave(const uint32_t *list, uint32_t n,
                             void *(*handler)(uint32_t id, void *priv, void *buf, uint32_t len),
                             void *priv, void (*token_handler)(void *token));
void    *prop_cleanup(void *token, uint32_t id);
void     prop_request_change(uint32_t id, const void *buf, uint32_t len);

#define PROP_FILE       0x02010002u
#define PROP_AUTO_OFF   0x80030009u     /* 2: no auto power off, 1: as set in the menu again. Canon does this around erasing a photo */
#define PROP_SHUTDOWN   0x80010001u     /* 0: asked to switch off, 3: does, 4: doesn't */


#endif
