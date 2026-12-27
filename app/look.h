/* look.h - fonts, icons and colors. Made by tools/mklook.py: change that instead.
 * The letters are Barlow Semi Condensed, (c) 2017 The Barlow Project Authors, OFL 1.1. */
#ifndef FB_LOOK_H
#define FB_LOOK_H
#include <stdint.h>

enum { BLACK, COAL, SLATE, GRAY, MIST, WHITE, RED, EMBER, AMBER, GREEN, SKIN, BROWN, SKY, NAVY, MOSS, ACCENT };
extern const uint32_t look_palette[16];

typedef struct { uint16_t at; uint8_t w, h; int8_t left, top; uint16_t adv4; } look_glyph;   /* adv4: quarters */
typedef struct { uint16_t first; uint8_t from, count, cap, line; } look_font;   /* cap: height of an H */
enum { F_SMALL, F_BODY, F_HEAD, F_TITLE, F_BIG };
extern const look_font look_fonts[];
extern const look_glyph look_glyphs[];
extern const uint8_t look_bits[];

#define S_DOT "\x7f"
#define S_DASH "\x80"
#define S_DOTS "\x81"
#define S_TIMES "\x82"
#define S_PLUSMINUS "\x83"
#define S_MINUS "\x84"
#define S_QUOTE "\x85"

enum { I_FILM, I_DEVELOP, I_ROLLS, I_SETTINGS, I_CAMERA, I_CHECK, I_WARN, I_NEXT, I_PAUSE, I_HELP };
#define ICON_W 54
#define ICON_H 24
extern const uint16_t look_icons[];

/* photographs: red, green and blue in 4 bits each -> the nearest entry; how much light the
 * entries are; 0..255 -> light, 0..1023; and light -> 0..15. Two to a byte, the first one low */
extern const uint8_t look_near[2048], look_to15[512];
extern const uint16_t look_light[16][3], look_tolight[256];

/* the picture at the start, in colors of its own; squeeze() in mklook.py says how it is packed */
extern const uint32_t look_start_palette[16];
extern const uint8_t look_start[];

#endif
