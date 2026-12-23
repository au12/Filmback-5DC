/*
 * stub.c - a stand-in for the main program that starts well, crashes or
 * hangs, for testing the starter. BEHAVE is good, slow, crash, hang or never.
 */
#include "../boot/starter.h"

#define good  0
#define crash 1
#define hang  2
#define never 3
#define slow  4

extern uint32_t _app_bss, _app_bss_end;
void app_start(fb_starter *s);
__attribute__((section(".header"), used)) static const fb_main head = {
    MAIN_MAGIC, MAIN_AT, 0, 0, app_start, (uint32_t)&_app_bss, (uint32_t)&_app_bss_end, VERSION, {0, 0, 0} };

static int count;                       /* so that there is something to clear */

static void say(const char *what)
{
    static char line[64]; int h, n = 0;
    while (*what) line[n++] = *what++;
    line[n++] = '\n';
    h = FIO_CreateFile("A:/STUB.TXT");
    FIO_WriteFile(h, (void *)((uint32_t)line | UNCACHED), 0);
    { char *u = (char *)((uint32_t)line | UNCACHED); int i; for (i = 0; i < n; i++) u[i] = line[i]; FIO_WriteFile(h, u, n); }
    FIO_CloseFile(h);
}

static void later(fb_starter *s) { msleep(1500); s->well = 1; }

void app_start(fb_starter *s)
{
    count += 1 + (int)s->how;
    say(count == 1 + (int)s->how ? VERSION " started" : VERSION " started with rubbish in its memory");
    if (BEHAVE == crash) ((void (*)(void))0x00D00000)();
    if (BEHAVE == hang) for (;;) msleep(1000);
    if (BEHAVE == slow) task_create("Slow", 0x1A, 0x1000, later, s);
    if (BEHAVE == good) s->well = 1;
}
