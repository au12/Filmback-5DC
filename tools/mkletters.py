#!/usr/bin/env python3
"""mkletters.py FONT.ttf - make app/letters.c: the letters on the film
cartridges, as outlines, so that they can be drawn around a cylinder at any
size.

The result is in the repository, so this only has to run again after a change
in here. It needs fonttools, and the font Barlow Condensed SemiBold (OFL, by
the Barlow Project Authors).

A capital is 100 high. Every letter is: how far to the next one, how many
closed lines it has, and for each of those how many corners and where they
are: x, and y from 32 below the line that the letters stand on.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import sys

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app", "letters.c")
CHARS = [chr(c) for c in range(33, 127) if chr(c) not in '"#$*;<=>@[\\]^_`{|}~']
LOOSE = 0.55                            # how far a curve may be from its corners


def flat(glyph, gs, k):
    """Its closed lines, with the curves as many short pieces."""
    pen = DecomposingRecordingPen(gs)
    glyph.draw(pen)
    out, at = [], None
    for op, a in pen.value:
        if op == "moveTo":
            out.append([a[0]])
            at = a[0]
        elif op == "lineTo":
            out[-1].append(a[0])
            at = a[0]
        elif op == "qCurveTo":
            for i in range(len(a) - 1):
                c = a[i]
                end = a[-1] if i == len(a) - 2 else ((a[i][0] + a[i + 1][0]) / 2, (a[i][1] + a[i + 1][1]) / 2)
                for s in range(1, 13):
                    t = s / 12
                    out[-1].append(tuple((1 - t) ** 2 * at[j] + 2 * t * (1 - t) * c[j] + t * t * end[j] for j in (0, 1)))
                at = end
    return [[(x * k, y * k) for x, y in c] for c in out]


def away(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = (dx * dx + dy * dy) ** 0.5
    if n < 1e-9:
        return ((p[0] - a[0]) ** 2 + (p[1] - a[1]) ** 2) ** 0.5
    return abs(dx * (p[1] - a[1]) - dy * (p[0] - a[0])) / n


def fewer(p):
    """Only the corners that matter."""
    if len(p) < 3:
        return p
    d, i = max((away(q, p[0], p[-1]), i) for i, q in enumerate(p))
    if d <= LOOSE:
        return [p[0], p[-1]]
    return fewer(p[:i + 1])[:-1] + fewer(p[i:])


def main():
    f = TTFont(sys.argv[1])
    gs, names, k = f.getGlyphSet(), f.getBestCmap(), 100 / f["OS/2"].sCapHeight
    data, at = [], {}
    for c in CHARS:
        g = gs[names[ord(c)]]
        at[c] = len(data)
        lines = []
        for p in flat(g, gs, k):
            if p[0] == p[-1]:
                p.pop()
            far = max(range(len(p)), key=lambda i: (p[i][0] - p[0][0]) ** 2 + (p[i][1] - p[0][1]) ** 2)
            q = fewer(p[:far + 1])[:-1] + fewer(p[far:] + p[:1])[:-1]
            q = [(min(max(round(x), 0), 255), min(max(round(y) + 32, 0), 255)) for x, y in q]
            lines.append([a for i, a in enumerate(q) if a != q[i - 1]])
        data += [round(g.width * k), len(lines)]
        for q in lines:
            data.append(len(q))
            for x, y in q:
                data += [x, y]
    with open(OUT, "w") as o:
        o.write("/* letters.c - made by tools/mkletters.py: Barlow Condensed SemiBold (OFL, docs/OFL.txt) as outlines. */\n#include \"app.h\"\n\n")
        o.write("const uint16_t letter_at[95] = {")
        for i in range(95):
            o.write("%s%d," % ("\n    " if i % 16 == 0 else " ", at.get(chr(i + 32), 65535)))
        o.write("\n};\n\nconst uint8_t letter_lines[] = {")
        for i, v in enumerate(data):
            o.write("%s%d," % ("\n    " if i % 32 == 0 else " ", v))
        o.write("\n};\n")
    print(len(CHARS), "letters,", len(data), "bytes")


main()
