#!/usr/bin/env python3
"""mklook.py FONTDIR - make app/look.c and app/look.h: the fonts, icons and
colors of Filmback's screens.

The results are in the repository, so this only has to run again after a
change in here. It needs freetype-py, cairocffi, numpy, and the font Barlow
Semi Condensed (OFL, by the Barlow Project Authors) as .ttf files named
barlow-semi-condensed-latin-{500,600}-normal.ttf.

The camera's back screen has 320 x 240 dots, but its overlay is 720 x 240:
everything is drawn 2.25 times too wide here and comes out right there.

GPL-2.0-or-later. Part of Filmback.
"""
import math
import os
import sys

import cairocffi as cairo
import freetype
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app")
WIDE = 2.25

# -------------------------------------------------------------- the colors
# name, sRGB, used for photographs
PALETTE = [
    ("BLACK", (0, 0, 0), 1),
    ("COAL", (34, 34, 36), 1),
    ("SLATE", (84, 84, 86), 1),
    ("GRAY", (140, 140, 142), 1),
    ("MIST", (198, 198, 198), 1),
    ("WHITE", (250, 249, 246), 1),
    ("RED", (232, 52, 30), 1),
    ("EMBER", (92, 18, 10), 1),
    ("AMBER", (250, 176, 40), 1),
    ("GREEN", (70, 168, 96), 1),
    ("SKIN", (222, 164, 128), 1),
    ("BROWN", (128, 78, 44), 1),
    ("SKY", (112, 166, 214), 1),
    ("NAVY", (28, 56, 128), 1),
    ("MOSS", (62, 82, 34), 1),
    ("ACCENT", (250, 176, 40), 0),      # the loaded film's own color
]


def yuv(rgb):
    """The overlay's color word: opaque, 16..235 brightness, signed U and V."""
    r, g, b = (x / 255 for x in rgb)
    y = 0.299 * r + 0.587 * g + 0.114 * b
    u, v = 0.564 * (b - y), 0.713 * (r - y)
    return 3 << 24 | round(16 + 219 * y) << 16 | (round(224 * u) & 255) << 8 | (round(224 * v) & 255)


def linear(c):
    c = np.asarray(c, float) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lab(lin):
    m = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    x = lin @ m.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(x > 0.008856, np.cbrt(np.maximum(x, 1e-9)), 7.787 * x + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


def photo_tables():
    """What the darkroom needs to show a photograph in these colors, by
    passing on what each dot gets wrong to its neighbors: the nearest entry
    for each of 4096 colors; the entries as amounts of light, 0..1023; and
    the way from 0..255 to light and from light to 0..15."""
    idx = [i for i, p in enumerate(PALETTE) if p[2]]
    pl = lab(np.array([linear(PALETTE[i][1]) for i in idx]))
    near = []
    for r in range(16):
        for g in range(16):
            for b in range(16):
                want = lab(linear((r * 17, g * 17, b * 17)))
                near.append(idx[int((((pl - want) ** 2) * [1.0, 0.6, 0.6]).sum(1).argmin())])
    light = [[round(float(x) * 1023) for x in linear(p[1])] for p in PALETTE]
    to = [round(float(linear(v)) * 1023) for v in range(256)]
    back = []
    for v in range(1024):
        x = v / 1023
        back.append(round((x * 12.92 if x <= 0.0031308 else 1.055 * x ** (1 / 2.4) - 0.055) * 15))
    return near, light, to, back


# ---------------------------------------------------------------- the fonts

def glyph(face, ch):
    face.load_char(ch, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_LIGHT)
    g = face.glyph
    b = g.bitmap
    a = np.array(b.buffer, np.uint8).reshape(b.rows, b.pitch)[:, :b.width] if b.width else np.zeros((0, 0), np.uint8)
    return np.round(a / 255 * 3).astype(int), g.bitmap_left, g.bitmap_top, (g.linearHoriAdvance / 65536)


ASCII = [chr(c) for c in range(32, 127)]
# signs that have no place in ASCII get the codes from 127 up
EXTRA = ["\u00b7", "\u2013", "\u2026", "\u00d7", "\u00b1", "\u2212", "\u2019"]
EXTRA_NAMES = ["DOT", "DASH", "DOTS", "TIMES", "PLUSMINUS", "MINUS", "QUOTE"]
FONTS = [("SMALL", 500, 13, ASCII + EXTRA), ("BODY", 500, 16.5, ASCII + EXTRA), ("HEAD", 600, 21, ASCII + EXTRA),
         ("TITLE", 600, 30, ASCII + EXTRA), ("BIG", 600, 58, list(" /0123456789"))]


# ---------------------------------------------------------------- the icons
# Drawn on a 24 x 24 square with round 2-wide lines.

def icon(draw):
    n, over = 24, 4
    s = cairo.ImageSurface(cairo.FORMAT_A8, int(n * WIDE) * over, n * over)
    c = cairo.Context(s)
    c.scale(WIDE * over, over)
    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_width(2)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    c.set_line_join(cairo.LINE_JOIN_ROUND)
    draw(c)
    s.flush()
    a = np.frombuffer(bytes(s.get_data()), np.uint8).reshape(n * over, s.get_stride())[:, :int(n * WIDE) * over]
    a = a.reshape(n, over, int(n * WIDE), over).mean((1, 3))
    return np.round(a / 255 * 3).astype(int)


def rrect(c, x, y, w, h, r):
    c.new_sub_path()
    c.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    c.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi)
    c.close_path()


def i_film(c):                          # a cartridge with its tongue out
    rrect(c, 4, 6, 9, 15, 1.5); c.stroke()
    c.move_to(6.5, 3); c.line_to(10.5, 3); c.stroke()
    c.move_to(13, 9); c.line_to(21, 9); c.line_to(21, 18); c.line_to(13, 18); c.stroke()
    for x in (16, 19):
        c.move_to(x - 0.4, 12.2); c.line_to(x - 0.4, 14.8); c.stroke()


def i_develop(c):                       # a print half out of the tray
    c.move_to(3, 13); c.line_to(5, 20); c.line_to(19, 20); c.line_to(21, 13); c.close_path(); c.stroke()
    c.move_to(7, 13); c.line_to(7, 4); c.line_to(17, 4); c.line_to(17, 13); c.stroke()
    c.move_to(9.6, 10.5); c.line_to(11.6, 7.8); c.line_to(13, 9.4); c.line_to(14.6, 7.6); c.stroke()


def i_rolls(c):                         # contact strips
    for y in (3.5, 10, 16.5):
        rrect(c, 3, y, 18, 4, 1); c.stroke()
    for y in (3.5, 10, 16.5):
        for x in (9, 15):
            c.move_to(x, y); c.line_to(x, y + 4); c.stroke()


def i_settings(c):                      # sliders
    for y, k in ((6, 15.5), (12, 8.5), (18, 13)):
        c.move_to(3, y); c.line_to(k - 2.8, y); c.stroke()
        c.move_to(k + 2.8, y); c.line_to(21, y); c.stroke()
        c.arc(k, y, 2.3, 0, 7); c.stroke()


def i_camera(c):
    rrect(c, 2.5, 7, 19, 13, 2); c.stroke()
    c.move_to(8, 7); c.line_to(9.3, 4); c.line_to(14.7, 4); c.line_to(16, 7); c.stroke()
    c.arc(12, 13.3, 3.6, 0, 7); c.stroke()


def i_check(c):
    c.set_line_width(2.6)
    c.move_to(5, 12.5); c.line_to(10, 17.5); c.line_to(19.5, 7); c.stroke()


def i_warn(c):
    c.move_to(12, 4); c.line_to(21, 19.5); c.line_to(3, 19.5); c.close_path(); c.stroke()
    c.move_to(12, 10); c.line_to(12, 13.6); c.stroke()
    c.arc(12, 16.6, 1.15, 0, 7); c.fill()


def i_next(c):
    c.move_to(9.5, 6.5); c.line_to(15, 12); c.line_to(9.5, 17.5); c.stroke()


def i_pause(c):
    c.set_line_width(3.4)
    c.move_to(8.5, 6.5); c.line_to(8.5, 17.5); c.stroke()
    c.move_to(15.5, 6.5); c.line_to(15.5, 17.5); c.stroke()


def i_help(c):
    c.arc(12, 12, 9, 0, 7); c.stroke()
    c.move_to(12, 11.2); c.line_to(12, 16.4); c.stroke()
    c.arc(12, 7.7, 1.25, 0, 7); c.fill()


ICONS = [("FILM", i_film), ("DEVELOP", i_develop), ("ROLLS", i_rolls), ("SETTINGS", i_settings), ("CAMERA", i_camera),
         ("CHECK", i_check), ("WARN", i_warn), ("NEXT", i_next), ("PAUSE", i_pause), ("HELP", i_help)]

# --------------------------------------------------------------- writing it

BITS = bytearray()


def pack(a):
    """Four steps of coverage, four to a byte, rows on byte boundaries."""
    at = len(BITS)
    for row in a:
        for x in range(0, len(row), 4):
            v = 0
            for k, p in enumerate(row[x:x + 4]):
                v |= int(p) << (2 * k)
            BITS.append(v)
    return at


def main():
    fontdir = sys.argv[1]
    glyphs, fonts = [], []
    for name, weight, px, chars in FONTS:
        f = freetype.Face(os.path.join(fontdir, f"barlow-semi-condensed-latin-{weight}-normal.ttf"))
        f.set_char_size(0, round(px * 64), round(72 * WIDE), 72)
        first = len(glyphs)
        tops = [glyph(f, c)[2] for c in ("H" if "H" in chars else "0")]
        for ch in chars:
            a, left, top, adv = glyph(f, ch)
            glyphs.append((pack(a), a.shape[1] if a.size else 0, a.shape[0], left, top, round(adv * 4), ch))
        fonts.append((name, first, ord(chars[0]) if len(chars) > 20 else 0, len(chars), tops[0], round(px * 1.22), chars))
    icons = [(n, pack(icon(d))) for n, d in ICONS]
    near, light, to, back = photo_tables()

    with open(os.path.join(OUT, "look.h"), "w") as h:
        h.write("/* look.h - fonts, icons and colors. Made by tools/mklook.py: change that instead.\n"
                " * The letters are Barlow Semi Condensed, (c) 2017 The Barlow Project Authors, OFL 1.1. */\n"
                "#ifndef FB_LOOK_H\n#define FB_LOOK_H\n#include <stdint.h>\n\n")
        h.write("enum { " + ", ".join(p[0] for p in PALETTE) + " };\n")
        h.write("extern const uint32_t look_palette[16];\n\n")
        h.write("typedef struct { uint16_t at; uint8_t w, h; int8_t left, top; uint16_t adv4; } look_glyph;   /* adv4: quarters */\n")
        h.write("typedef struct { uint16_t first; uint8_t from, count, cap, line; } look_font;   /* cap: height of an H */\n")
        h.write("enum { " + ", ".join("F_" + f[0] for f in fonts) + " };\n")
        h.write("extern const look_font look_fonts[];\nextern const look_glyph look_glyphs[];\nextern const uint8_t look_bits[];\n\n")
        for i, n in enumerate(EXTRA_NAMES):
            h.write(f'#define S_{n} "\\x{127 + i:02x}"\n')
        h.write("\nenum { " + ", ".join("I_" + n for n, _ in icons) + " };\n")
        h.write(f"#define ICON_W {int(24 * WIDE)}\n#define ICON_H 24\nextern const uint16_t look_icons[];\n\n")
        h.write("/* photographs: red, green and blue in 4 bits each -> the nearest entry; how much light the\n"
                " * entries are; 0..255 -> light, 0..1023; and light -> 0..15 */\n"
                "extern const uint8_t look_near[4096], look_to15[1024];\n"
                "extern const uint16_t look_light[16][3], look_tolight[256];\n\n#endif\n")
    with open(os.path.join(OUT, "look.c"), "w") as c:
        c.write("/* look.c - made by tools/mklook.py; see look.h. */\n#include \"look.h\"\n\n")
        c.write("const uint32_t look_palette[16] = {\n" + "".join(f"    0x{yuv(p[1]):08X},  /* {p[0]:6s} {p[1]} */\n" for p in PALETTE) + "};\n\n")
        c.write("const look_font look_fonts[] = {\n" + "".join(
            f"    {{{first}, {start}, {count}, {cap}, {line}}},  /* {n} */\n" for n, first, start, count, cap, line, _ in fonts) + "};\n\n")
        c.write("const look_glyph look_glyphs[] = {\n" + "".join(
            f"    {{{at}, {w}, {hh}, {left}, {top}, {adv}}},\n" for at, w, hh, left, top, adv, _ in glyphs) + "};\n\n")
        c.write("const uint16_t look_icons[] = {" + ", ".join(str(at) for _, at in icons) + "};\n\n")
        c.write("const uint16_t look_light[16][3] = {" + ", ".join("{%d, %d, %d}" % tuple(x) for x in light) + "};\n\n")
        for typ, name, data, per in (("uint8_t", "look_bits", BITS, 32), ("uint8_t", "look_near[4096]", near, 32),
                                     ("uint8_t", "look_to15[1024]", back, 32), ("uint16_t", "look_tolight[256]", to, 20)):
            c.write(f"const {typ} {name}{'' if '[' in name else '[]'} = {{\n")
            for i in range(0, len(data), per):
                c.write(",".join(str(x) for x in data[i:i + per]) + ",\n")
            c.write("};\n\n")
    print(f"{len(glyphs)} glyphs, {len(BITS)} bytes of bits")


if __name__ == "__main__":
    main()
