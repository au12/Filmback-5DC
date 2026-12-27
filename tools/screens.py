#!/usr/bin/env python3
"""screens.py - takes the pictures in the documentation again.

    make screens                             docs/screenshots and docs/films
    screens.py samples [GOLD200.FLM ...]     docs/films only, or only what shows those films

The screens come out of the virtual 5D, which runs the same files that go
on the camera's card. The raws are made from the photos in docs/photos.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, os.path.join(ROOT, "tests"))
import mkraw  # noqa: E402
from rig import CARD, CLOSE, OPEN, OUT, fresh_card, load_film, run, setting  # noqa: E402

PHOTOS = os.path.join(ROOT, "docs", "photos")
SHOTS = os.path.join(ROOT, "docs", "screenshots")
SAMPLES = os.path.join(ROOT, "docs", "films")
T = tempfile.mkdtemp(prefix="fbscreens-")
NAMES = ["coffee", "cat", "rocket", "station", "aurora"]

SHELF = [x.strip() for x in open(os.path.join(ROOT, "films", "ORDER.TXT"))]


def way(a, b):
    """So many films down the shelf from one to the other."""
    return SHELF.index(b + ".FLM") - SHELF.index(a + ".FLM")


def scene(name, w, h):
    """A finished picture back to something like the light in front of the
    camera: the tone curve of a print undone."""
    im = Image.open(os.path.join(PHOTOS, name + ".jpg")).convert("RGB")
    s = max(w / im.width, h / im.height)
    im = im.resize((max(w, round(im.width * s)), max(h, round(im.height * s))), Image.LANCZOS)
    x, y = (im.width - w) // 2, (im.height - h) // 2
    p = np.asarray(im.crop((x, y, x + w, y + h))).astype(np.float32) / 255
    light = np.clip(mkraw.unsrgb(p), 0, .985)
    k = .18 ** 1.35 * (1 / .18 - 1)
    return ((light * k / (1 - light)) ** (1 / 1.35) * .72).astype(np.float32)


def raws(w, h):
    keep = mkraw.IMG_W, mkraw.IMG_H
    mkraw.set_size(w, h)
    out = {}
    for i, n in enumerate(NAMES):
        out[n] = os.path.join(T, f"{n}{w}.cr2")
        data, _ = mkraw.make_cr2(scene(n, w, h), [200, 100, 400, 800, 1600][i], seed=i + 1, small_preview=w < 1000,
                                 shutter=[(1, 60), (1, 125), (1, 30), (1, 15), (2, 1)][i], fnum=[(28, 10), (56, 10), (8, 1), (4, 1), (28, 10)][i])
        open(out[n], "wb").write(data)
    mkraw.set_size(*keep)
    return out


def screens(part):
    """part 0: a card and its rolls. 1: a full roll and the contact sheet."""
    os.makedirs(SHOTS, exist_ok=True)
    raw = raws(1920, 1280)
    c = fresh_card()
    number, made = 1, []

    def go(script, *options):
        r = run(c, "wait 2500\n" + script + "\nwait 300", "--quiet", "--first-number", number, *options)
        assert not r.crashed, r.why

    def shot(name):
        made.append(name)
        return f"wait 400\nscreen {SHOTS}/{name}.png\n"

    def shoot(n, start=0):
        nonlocal number
        go("".join(f"shoot {raw[NAMES[(start + i) % 5]]}\nwait 250\n" for i in range(n)) + "wait 1500")
        number += n

    if part == 0:
        go("press trash\n" + shot("start") + "wait 900\n" + shot("welcome") + "press set\nwait 900\npress wheel-down\nwait 700\n" + shot("shelf")
           + "press set\nwait 900\n" + shot("load") + "press set\nwait 400\n" + CLOSE)
        shoot(14)
        go(OPEN + shot("home"))
        go(OPEN + "press set\n" + shot("before") + "press set\nuntil-file DCIM/ROLL0001/IMG_0006.JPG 90000\nwait 1900\n" + shot("darkroom")
           + "until-file DCIM/ROLL0001/IMG_0014.JPG 200000\nwait 2500\n" + shot("developed"))
        # the next roll in black and white. With nothing to develop, Film is chosen first
        go(OPEN + "press set\nwait 200\npress wheel-down %d\nwait 100\n" % way("GOLD200", "HP5") + shot("shelf-bw") + "press set\nwait 900\npress set\nwait 400\n" + CLOSE)
        shoot(26, 1)
        go(OPEN + "press right 2\npress set\n" + shot("rolls") + "press wheel-down\npress set\n" + shot("roll") + "press set\nwait 300\npress wheel-down 2\nwait 2500\n" + shot("prints"))
        go(OPEN + "press right 3\npress set\npress wheel-down 8\n" + shot("settings"))
        go(OPEN + "press info\nwait 200\n" + shot("help") + "press set\n" + shot("how"))
    else:
        # twelve frames, and the screen comes up by itself
        go(load_film(way(SHELF[0][:-4], "VISION5"), 12, True))
        go("".join(f"shoot {raw[NAMES[i % 5]]}\nwait 250\n" for i in range(12)) + "wait 11500\n" + shot("full"))
        c.close()
        c, number = fresh_card(), 1         # the contact sheet: one left out, two made lighter
        go(load_film(way(SHELF[0][:-4], "PORTR160"), 36, True))
        setting(c, 50, 1)
        shoot(17)
        go(OPEN + "press set\nwait 9000\npress wheel-down 3\npress set\npress set\nwait 200\npress menu\npress right 3\npress up 2\npress right 2\npress set\npress up\nwait 2500\n" + shot("large")
           + "press menu\npress left 3\nwait 5000\n" + shot("contact"))
    c.close()
    for f in made:                      # a screen has sixteen colors
        f = os.path.join(SHOTS, f + ".png")
        Image.open(f).convert("RGB").quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).save(f, optimize=True)


def samples(only=()):
    """Every film on the same four photos, and six films on one photo."""
    os.makedirs(SAMPLES, exist_ok=True)
    raw = raws(1440, 960)
    folder = os.path.join(CARD, "FILMBACK", "FILMS")
    order = [x.strip() for x in open(os.path.join(folder, "ORDER.TXT")) if x.strip() and (not only or x.strip() in only)]
    out = os.path.join(T, "print.jpg")

    def printed(film, photo, w, h):
        subprocess.run([os.path.join(OUT, "fbdev"), os.path.join(folder, film), raw[photo], out], check=True, capture_output=True)
        return Image.open(out).convert("RGB").resize((w, h), Image.LANCZOS)

    for f in order:
        s = Image.new("RGB", (360 * 4 + 18, 240), (255, 255, 255))
        for i, n in enumerate(["coffee", "cat", "rocket", "station"]):
            s.paste(printed(f, n, 360, 240), (i * 366, 0))
        s.save(os.path.join(SAMPLES, f.split(".")[0].lower() + ".jpg"), quality=86)
    s = Image.new("RGB", (480 * 3 + 16, 320 * 2 + 8), (255, 255, 255))
    six = ["PORTR400.FLM", "GOLD200.FLM", "VELVIA50.FLM", "KODACHRM.FLM", "CINE800T.FLM", "TRIX400.FLM"]
    if only and not set(six) & set(only):
        return
    for i, f in enumerate(six):
        s.paste(printed(f, "cat" if i < 3 else "rocket", 480, 320), (i % 3 * 488, i // 3 * 328))
    s.save(os.path.join(SAMPLES, "sheet.jpg"), quality=88)


if __name__ == "__main__":
    what = sys.argv[1:] or ["screens", "samples"]
    with ProcessPoolExecutor(3) as pool:
        jobs = [pool.submit(screens, i) for i in (0, 1) if "screens" in what] + ([pool.submit(samples, [w for w in what if w.endswith(".FLM")])] if "samples" in what else [])
        for j in jobs:
            j.result()
