#!/usr/bin/env python3
"""engine.py - the film engine: the same print everywhere, and never a crash.

  1. every assembly loop against its C version, on random data (armtest)
  2. whole frames: the ARM build with assembly, the one without, and the
     computer's version must make the same picture, dot for dot
  3. what the numbers say: a gray card stays gray, brightness lands where it
     should, more exposure makes brighter prints, grain is even
  4. damaged raws and recipes, under the address and overflow checkers

GPL-2.0-or-later. Part of Filmback.
"""
import glob
import os
import random
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np

import photos
from rig import HERE, OUT, Checks, picture

photos.make()
check = Checks("engine")
rng = random.Random(4)
tool = lambda n: os.path.join(OUT, n)
FILMS = sorted(glob.glob(os.path.join(HERE, "..", "films", "*.FLM")))
TMP = os.path.join(OUT, "engine-tmp")
os.makedirs(TMP, exist_ok=True)
tmp = lambda n: os.path.join(TMP, n)


def sh(*a, env=None):
    return subprocess.run([str(x) for x in a], capture_output=True, env={**os.environ, **(env or {})})


# ---- 1
r = sh(tool("armtest"), tool("arm-fast.elf"))
check(r.returncode == 0, "assembly and C agree", (r.stdout + r.stderr).decode()[-400:])

# ---- 2
layers = tmp("layers.flm")              # a film whose layers see each other's light
open(layers, "w").write("NAME Layers\nCONTRAST 92\nLAYERS 70 26 4 -6 104 2 3 12 85\nMIX 110 -8 -2 0 100 0 0 -4 104\nCURVE 0 6 128 126 255 250\nHALATION 60 232 26\nGRAIN 20\n")
for i, film in enumerate([*FILMS, layers]):
    raw = photos.path(f"s{i % 6}")
    out = [tmp("fast.jpg"), tmp("plain.jpg"), tmp("pc.jpg")]
    date = ["--stamp", i % 4]           # every kind of date, and none
    a = sh(tool("armbench"), tool("arm-fast.elf"), film, raw, out[0], *date)
    b = sh(tool("armbench"), tool("arm-plain.elf"), film, raw, out[1], *date)
    c = sh(tool("fbdev"), film, raw, out[2], *date)
    name = os.path.basename(film)
    if not check(a.returncode == b.returncode == c.returncode == 0, f"{name} develops", (a.stderr + b.stderr + c.stderr).decode()):
        continue
    d = [open(x, "rb").read() for x in out]
    check(d[0] == d[1], f"{name}: assembly and C make the same file")
    p, q = picture(d[0]), picture(d[2])
    check(p is not None and p.shape == (432, 640, 3), f"{name}: the print is a whole JPEG")
    check(q is not None and (p == q).all(), f"{name}: the camera and the computer make the same picture")
    if i < 3:                           # without going back to the top at the end
        sh(tool("fbdev"), film, raw, tmp("once.jpg"), "--no-thumb", *date)
        once = open(tmp("once.jpg"), "rb").read()
        check(len(once) == len(d[2]) and (picture(once) == q).all() and once[16384:] == d[2][16384:], f"{name}: the same without a thumbnail")

# ---- 3
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import mkraw  # noqa: E402
keep = mkraw.IMG_W, mkraw.IMG_H
mkraw.set_size(640, 432)
plain = os.path.join(HERE, "..", "films", "PLAIN.FLM")


def gray(level, *options, film=plain, gains=(2.05, 1.0, 1.52)):
    data, _ = mkraw.make_cr2(np.full((432, 640, 3), level, np.float32), 100, gains=gains, small_preview=True)
    open(tmp("g.cr2"), "wb").write(data)
    r = sh(tool("fbdev"), film, tmp("g.cr2"), tmp("g.jpg"), *options)
    return picture(open(tmp("g.jpg"), "rb").read()).reshape(-1, 3).mean(0) if r.returncode == 0 else np.zeros(3)


mid = gray(0.125)
check(abs(mid - mid.mean()).max() < 1.0, "a gray card stays gray", mid)
check(110 < mid.mean() < 126, "middle gray is middle gray", mid)
levels = [gray(x).mean() for x in (0.004, 0.02, 0.06, 0.125, 0.25, 0.5, 0.95)]
check(all(b > a + 5 for a, b in zip(levels, levels[1:])), "more light, brighter print", levels)
check(levels[0] < 12 and levels[-1] > 235, "black is black and white is white", levels)
check(abs(gray(0.0625, "--ev", 1).mean() - mid.mean()) < 1.5, "one stop up is one stop up")
check(abs(gray(0.25, "--ev", -1).mean() - mid.mean()) < 1.5, "one stop down is one stop down")
warm = gray(0.125, gains=(1.3, 1.0, 2.6))
check(abs(warm - warm.mean()).max() < 1.5, "lamp light is balanced away", warm)

# what the film's layers see of the light
word = tmp("word.flm")


def layered(line, start="NAME A", of=None):
    """The print of a recipe with that line in it, or what fbdev says."""
    open(word, "w").write(f"{start}\n{line}\n")
    r = sh(tool("fbdev"), word, of or tmp("g.cr2"), tmp("w.jpg"), "--seed", 1)
    return open(tmp("w.jpg"), "rb").read() if r.returncode == 0 else (r.stdout + r.stderr).decode()


colors = photos.path("s1")
none, same, twice, half = (layered(x, of=colors) for x in ("", "LAYERS 100 0 0 0 100 0 0 0 100", "LAYERS 140 60 0 0 200 0 -20 20 200", "LAYERS 70 30 0 0 100 0 -10 10 100"))
check(none == same, "LAYERS that see one color each change nothing")
check(none != half and twice == half, "a row of LAYERS is brought to 100")
check(layered("LAYERS 70 30 0 0 100 0 0 0 100", "NAME A\nBW 30 59 11", colors) == layered("", "NAME A\nBW 30 59 11", colors), "black and white has BW, not LAYERS")
check("line 2" in str(layered("LAYERS 100 0 0 10 5 0 0 0 100")) and "line 2" in str(layered("LAYERS 100 0 0 0 100 0")), "a row of LAYERS that adds up to nothing is a mistake", layered("LAYERS 100 0 0 10 5 0 0 0 100")[:80])
for x in (.004, .02, .125, .5, .95):
    open(word, "w").write("NAME A\nLAYERS 60 30 10 -20 130 -10 5 25 70\n")
    a, b = gray(x, "--no-grain", film=word), gray(x, "--no-grain")
    check(abs(a - b).max() < .5, f"a gray of {x} stays gray, whatever the layers see", (a, b))

# grain must look like dust, not like cloth: the same across as down, and
# without a rhythm
for film in FILMS:
    name = os.path.basename(film)
    data, _ = mkraw.make_cr2(np.full((432, 640, 3), .125, np.float32), 50, seed=9, small_preview=True)
    open(tmp("g.cr2"), "wb").write(data)
    with_, without = [], []
    for out, more in ((with_, []), (without, ["--no-grain"])):
        sh(tool("fbdev"), film, tmp("g.cr2"), tmp("g.jpg"), "--quality", 98, *more)
        out.append(picture(open(tmp("g.jpg"), "rb").read()).astype(float).mean(2)[24:408, 32:608])
    g = with_[0] - without[0]
    if b"GRAIN " not in open(film, "rb").read():
        check(abs(g).max() < 1, f"{name}: no grain where the recipe has none")
        continue
    g -= g.mean()
    f = np.fft.fft2(g)
    c = np.fft.ifft2(abs(f) ** 2).real
    c /= c[0, 0]
    down, across = c[1:17, 0], c[0, 1:17]
    check(abs(down - across).max() < .12, f"{name}: the grain is the same across as down", np.round([down[:6], across[:6]], 2))
    check(abs(c[5:200, 0]).max() < .12 and abs(c[0, 5:300]).max() < .12, f"{name}: the grain has no rhythm",
          np.round([abs(c[5:200, 0]).max(), abs(c[0, 5:300]).max()], 2))
    rows, cols = abs(np.diff(g, axis=0)).mean(1), abs(np.diff(g, axis=1)).mean(0)
    check(rows.max() < rows.mean() * 1.9 and cols.max() < cols.mean() * 1.9, f"{name}: no seams in the grain",
          np.round([rows.max() / rows.mean(), cols.max() / cols.mean()], 2))
# ---- on larger ones: spots, specks of color, the glow, and grain that never repeats
mkraw.set_size(2176, 1456)
flat = lambda v: np.broadcast_to(np.asarray(v, np.float32), (1456, 2176, 3)).copy()
to_sensor = mkraw.to_sensor


def shot(img, film, *options, iso=100, spots=None):
    """The print of a picture. spots: what to do to the raw samples first."""
    def spoiled(*a):
        raw, cam = to_sensor(*a)
        if spots:
            spots(raw)
        return raw, cam
    mkraw.to_sensor = spoiled
    data, _ = mkraw.make_cr2(img, iso, seed=6, small_preview=True)
    mkraw.to_sensor = to_sensor
    open(tmp("b.cr2"), "wb").write(data)
    r = sh(tool("fbdev"), film, tmp("b.cr2"), tmp("b.jpg"), "--quality", 98, *options)
    if r.returncode:
        raise SystemExit(r.stderr.decode())
    return picture(open(tmp("b.jpg"), "rb").read()).astype(float)


film = lambda n: os.path.join(HERE, "..", "films", n + ".FLM")
y0, x0 = mkraw.RAW_H - 1456, mkraw.RAW_W - 2176
at = [(y0 + 101 + 37 * i, x0 + 150 + 83 * j + i) for i in range(30) for j in range(20)]


def hot(raw):
    for i, (y, x) in enumerate(at):
        raw[y, x] = min(3692, raw[y, x] + 150 + 60 * (i % 7))


clean = shot(flat(.02), film("PLAIN"))
spotty = shot(flat(.02), film("PLAIN"), spots=hot)
diff = abs(spotty - clean).max(2)
left = sum(diff[max(y - y0 - 3, 0):y - y0 + 4, max(x - x0 - 3, 0):x - x0 + 4].max() > 14 for y, x in at)
check(left <= len(at) // 50, "hot pixels are gone", f"{left} of {len(at)} are left")

img = flat(.004)
stars = [(60 + 41 * i, 90 + 97 * j) for i in range(30) for j in range(20)]
for y, x in stars:                      # a star is soft: the lens makes it a few dots wide
    yy, xx = np.mgrid[-3:4, -3:4]
    img[y - 3:y + 4, x - 3:x + 4] += (.35 * np.exp(-(yy ** 2 + xx ** 2) / (2 * .8 ** 2)))[..., None]
p = shot(img, film("PLAIN")).mean(2)
seen = [p[y - 1:y + 2, x - 1:x + 2].max() for y, x in stars]
check(min(seen) > .75 * np.median(seen) and np.median(seen) > 90, "stars stay", (min(seen), np.median(seen)))

noisy = shot(flat(.03), film("PLAIN"), iso=3200)[200:1200, 200:2000]
red = noisy[..., 0] - noisy[..., 1]
red = red[:red.shape[0] // 4 * 4, :red.shape[1] // 4 * 4].reshape(250, 4, 450, 4).mean((1, 3)).std()
check(red < 4.2, "few specks of color at ISO 3200", red)
img = flat((.25, .05, .05))
img[:, 1088:] = (.05, .05, .25)
p = shot(img, film("PLAIN"), iso=1600)[100:1300].mean(0)
step = (p[:, 0] - p[:, 2] - (p[1200:2000, 0] - p[1200:2000, 2]).mean()) / ((p[200:900, 0] - p[200:900, 2]).mean() - (p[1200:2000, 0] - p[1200:2000, 2]).mean())
check(step[1078] > .93 and step[1098] < .07, "where two colors meet, both stay", np.round(step[1076:1102:3], 2))

# a lamp, 110 times what the sensor can hold, in the dark; and half a white sky
yy, xx = np.mgrid[:1456, :2176]
img = flat(.003)
img[(yy - 700) ** 2 + (xx - 1000) ** 2 < 16] = (110, 100, 80)
none = tmp("none.flm")
open(none, "w").write(re.sub(r"HALATION.*", "HALATION 0 150 26", open(film("CINE800T")).read()))
g = shot(img, film("CINE800T"), "--no-grain") - shot(img, none, "--no-grain")
r = np.hypot(yy - 700, xx - 1000) * 2   # in dots of a whole print
ring = lambda a, b: g[(r >= a) & (r < b)].mean(0)
near, top, far = ring(14, 18), ring(29, 37), ring(110, 130)
check(top[0] > 40 and top[0] > near[0] + 8 and far[0] < top[0] / 4, "a lamp has a ring round it", np.round([near, top, far]))
check(top[0] > 2 * top[1] and top[0] > 2 * top[2], "and on CineStill it is red", np.round(top))
img = flat(.05)
img[:, 1088:] = 1.5
g = shot(img, film("CINE800T"), "--no-grain") - shot(img, none, "--no-grain")
check(1 < g[200:1200, 1066:1076, 0].mean() < 60, "a white sky glows a little, not like a lamp", g[200:1200, 1066:1076].mean((0, 1)))
img[:, 1088:] = .3
g = shot(img, film("CINE800T"), "--no-grain") - shot(img, none, "--no-grain")
check(abs(g[200:1200, 1300:2000]).max() < 2, "a light wall gets nothing added inside", abs(g[200:1200, 1300:2000]).max())

# a red and a green lamp, just as bright; and a window: its corners are no lamps
img = flat(.003)
img[(yy - 700) ** 2 + (xx - 500) ** 2 < 800] = (2, .04, .04)
img[(yy - 700) ** 2 + (xx - 1300) ** 2 < 800] = (.04, 2, .04)
g = shot(img, film("CINE800T"), "--no-grain") - shot(img, none, "--no-grain")
red, green = (g[..., 0][abs(np.hypot(yy - 700, xx - x) - 41) < 3].mean() for x in (500, 1300))
check(red > 15 and red > 2 * green, "a red lamp glows, a green one hardly", np.round([red, green]))
img = flat(.05)
img[400:1000, 700:1500] = 4
g = shot(img, film("CINE800T"), "--no-grain") - shot(img, none, "--no-grain")
corner, side = g[380:394, 680:694, 0].mean(), g[600:800, 680:694, 0].mean()
check(corner < side + 4, "a window glows along its sides, not from its corners", np.round([corner, side]))

g = shot(flat(.125), film("TRIX400"))[8:1448, 8:2168].mean(2)
g -= g.mean()
c = np.fft.ifft2(abs(np.fft.fft2(g)) ** 2).real
c /= c[0, 0]
c[:8, :8] = c[-8:, :8] = c[:8, -8:] = c[-8:, -8:] = 0
check(abs(c).max() < .06, "no piece of the grain comes back", abs(c).max())
a, b = (shot(flat(.125), film("TRIX400"), "--seed", n)[8:1448, 8:2168].mean(2) for n in (1, 2))
check(abs(np.corrcoef(a.ravel(), b.ravel())[0, 1]) < .1, "every photo has grain of its own", np.corrcoef(a.ravel(), b.ravel())[0, 1])

# ---- the date in the corner, and the contact sheet's small pictures
img = flat(.05)
none_, dated = shot(img, film("PORTR400"), "--no-grain"), [shot(img, film("PORTR400"), "--no-grain", "--stamp", n) for n in (1, 2, 3)]
for n, p in enumerate(dated, 1):
    g = (p - none_).sum(2)
    y, x = np.nonzero(g > 60)
    check(len(y) > 500 and y.min() > 1456 * .85 and y.max() < 1456 * .985 and x.min() > 2176 * .6 and x.max() < 2176 * .985, f"date {n} is in the lower right corner",
          (len(y), y.min() if len(y) else 0, x.min() if len(x) else 0))
    lit = p[g > g.max() * .7].mean(0)
    check(lit[0] > lit[1] + 20 and lit[1] > lit[2] + 10, f"date {n} is orange light", np.round(lit))
    check(abs(p - none_)[:1200].max() < 1, f"date {n} leaves the rest of the picture alone")
check(all(abs(a - b).max() > 100 for a, b in ((dated[0], dated[1]), (dated[1], dated[2]))), "there are three kinds of it")
bw = shot(img, film("TRIX400"), "--no-grain", "--stamp", 1)
check(np.ptp(bw, axis=2).max() < 3 and bw[1238:].max() > 200, "on black and white film it is white")

# (flat pieces: where there is detail, a small picture averages the light, and a print shrunk afterwards its dots)
patches = np.random.default_rng(3).uniform(.01, .8, (4, 6, 3)).astype(np.float32)
img = np.repeat(np.repeat(patches, 364, 0), 363, 1)[:, :2176]
for name in ("PORTR400", "VELVIA50", "TRIX400", "CINE800T"):
    for more in ([], ["--auto"], ["--ev", 1]):
        big = shot(img, film(name), "--no-grain", "--no-glow", *more)
        sh(tool("fbdev"), film(name), tmp("b.cr2"), tmp("b.ppm"), "--look", 96, 28, *more)
        tiny = picture(open(tmp("b.ppm"), "rb").read()).astype(float)
        d = [tiny[i * 7 + 3, j * 16 + 8] - big[i * 364 + 182, j * 363 + 180] for i in range(4) for j in range(6)]
        check(np.abs(d).max() < 16 and np.abs(np.mean(d, 0)).max() < 3, f"{name} {more}: the contact sheet shows what the print will be", np.round([np.abs(d).max(0), np.mean(d, 0)], 1))
        # the same over the whole screen, from there and from the developing itself
        sh(tool("fbdev-san"), film(name), tmp("b.cr2"), tmp("b.yuv"), "--view", *more, env={"ASAN_OPTIONS": "detect_leaks=0"})
        sh(tool("fbdev"), film(name), tmp("b.cr2"), tmp("b.jpg"), "--large", tmp("c.yuv"), "--no-grain", "--no-glow", *more)
        for n, what in ("b.yuv", "from the raw"), ("c.yuv", "from the print"):
            y = np.frombuffer(open(tmp(n), "rb").read(), np.uint8)
            check(len(y) == 384 * 256 * 3 // 2, f"{name} {more}: the large copy {what} is whole", len(y))
            lum = big @ [.299, .587, .114]
            d = [float(y[(i * 64 + 32) * 384 + j * 64 + 32]) - lum[i * 364 + 182, j * 363 + 180] for i in range(4) for j in range(6)]
            check(np.abs(d).max() < 16 and abs(np.mean(d)) < 3, f"{name} {more}: the large copy {what} is what the print will be", np.round([np.abs(d).max(), np.mean(d)], 1))
mkraw.set_size(*keep)

# ---- 4
SAN = {"ASAN_OPTIONS": "detect_leaks=0"}
good = open(photos.path("s1"), "rb").read()
data_at = len(good) - 380000
FUZZ = int(os.environ.get("FB_FUZZ", 120))


def harmless(name, d, film=None):
    """d: a damaged raw, or a strange recipe."""
    at = tmp(name)
    open(at, "wb").write(d)
    r = sh(tool("fbdev-san"), film or at, at if film else photos.path("s0"), at + ".jpg", *(["--auto"] if film else []), env=SAN)
    for f in (at, at + ".jpg"):
        if os.path.exists(f):
            os.remove(f)
    return not (b"Sanitizer" in r.stderr or b"runtime error" in r.stderr or r.returncode < 0), f"{name} does no harm", r.stderr[-600:].decode("latin-1")


pool, tried = ThreadPoolExecutor(os.cpu_count()), []


def settle(most):
    """No more than so many at a time: a raw is large."""
    while len(tried) > most:
        check(*tried.pop(0).result())


for n in range(FUZZ):
    d = bytearray(good)
    kind = n % 5
    if kind == 0:                       # a few wrong bytes in the lists at the front
        for _ in range(rng.randint(1, 12)):
            d[rng.randrange(0, 4096)] = rng.randrange(256)
    elif kind == 1:                     # a wrong number that points somewhere
        at = rng.randrange(8, 2048) & ~1
        d[at:at + 4] = rng.choice([b"\xff\xff\xff\xff", b"\0\0\0\0", b"\xff\xff\xff\x7f", os.urandom(4)])
    elif kind == 2:                     # cut short
        d = d[:rng.randrange(0, len(d))]
    elif kind == 3:                     # wrong bytes in the picture data
        for _ in range(rng.randint(1, 40)):
            d[rng.randrange(data_at, len(d))] = rng.randrange(256)
    else:                               # a hole
        at = rng.randrange(0, len(d) - 5000)
        d[at:at + 5000] = rng.choice([bytes(5000), b"\xff" * 5000, os.urandom(5000)])
    tried.append(pool.submit(harmless, f"damaged raw {n}", bytes(d), rng.choice(FILMS)))
    settle(20)
text = open(FILMS[0], "rb").read() + b"LAYERS 80 15 5 5 90 5 0 10 90\n"
for n in range(FUZZ):
    d = bytearray(text)
    for _ in range(rng.randint(1, 30)):
        k = rng.random()
        at = rng.randrange(len(d))
        if k < .4:
            d[at] = rng.randrange(256)
        elif k < .7:
            d[at:at] = rng.choice([b" 999999999", b" -999999", b"\n", b" 0 0", b".", b"\0", b"#", b" 1e9"])
        else:
            del d[at:at + rng.randint(1, 40)]
    tried.append(pool.submit(harmless, f"strange recipe {n}", bytes(d)))
settle(0)
check.done()
