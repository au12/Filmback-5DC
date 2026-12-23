/*
 * start.c - where the main program begins.
 *
 * The starter has checked this file, loaded it, and calls app_start(). That
 * makes three tasks and hooks up the buttons, and returns.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

extern uint32_t _app_bss, _app_bss_end;
void app_start(fb_starter *s);

__attribute__((section(".header"), used)) static const fb_main head = {
    MAIN_MAGIC, MAIN_AT, 0, 0, app_start, (uint32_t)&_app_bss, (uint32_t)&_app_bss_end, VERSION, { 0, 0, 0 } };

fb_starter *boot;
volatile int going_off, new_photos;
volatile uint32_t last_photo;

uint32_t now(void) { return tickGet() * 10; }

/* ---------------------------- what Canon tells everybody about itself */

static const uint32_t interests[] = { PROP_FILE, PROP_SHUTDOWN, PROP_ABORT };
static void *token;
static uint32_t last_number, numbers, shutdowns;
static volatile uint32_t off_since;

/* The signs of a switch-off were found by watching, not from a manual. So
 * if the camera is still there some seconds later, it was something else. */
static void switched_off(void) { off_since = now(); going_off = 1; }

int false_alarm(void)
{
    if (!going_off || now() - off_since < 5000) return 0;
    going_off = 0;
    note("that was not a switch-off");
    return 1;
}

static void have_token(void *t) { token = t; }

/* Runs in a task of Canon's: take a note, say thank you, leave. */
static void *heard(uint32_t id, void *priv, void *buf, uint32_t n)
{
    (void)priv;
    if (buf && n >= 4) {
        uint32_t v = *(uint32_t *)buf;
        /* 0 is a request to switch off, but also what it says at first */
        if (id == PROP_SHUTDOWN) { if (shutdowns++ && v == 0) switched_off(); }
        else if (id == PROP_ABORT) { if (v == 1) switched_off(); }
        else if (id == PROP_FILE) {
            /* the first call only tells how things stand */
            if (numbers++ && v != last_number) { new_photos++; last_photo = now(); }
            last_number = v;
        }
    }
    return prop_cleanup(token, id);
}

void app_start(fb_starter *s)
{
    boot = s;
    note("Filmback %s, start %d", VERSION, (int)s->how);
    card_start();
    lab_start();
    ui_start();
    prop_register_slave(interests, COUNT(interests), heard, 0, have_token);
    s->button = ui_button;
    s->dial = ui_dial;
    s->off = switched_off;
}
