#!/usr/bin/env python3
"""
view.py - photos over the whole screen: a developed roll, the contact sheet's,
and Canon's own layer for photos with every answer it may give.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

import photos
from rig import CARD, OPEN, OUT, Checks, State, fresh_card, hashes, key, load_film, run, setting, shots, small

check = Checks("view")
photos.make()
SHEET, LAYER, WENT = 50, 53, 54
FILM = "GOLD200.FLM"
LOOK = OPEN + "press right 1\npress set\nwait 200\npress set\nwait 200\npress set\nwait 1500\nat prints\n"     # Rolls, the newest, look at its prints
T = tempfile.mkdtemp(prefix="fbview-")


def go(card, script, what, *options, crash=0):
    before = hashes(card)
    r = run(card, "wait 2500\n" + script + "\nwait 300", "--quiet", *options)
    after = hashes(card)
    check(r.crashed == crash, f"{what}: nothing breaks", r.why)
    check(r.nvram == 0 and r.flash == 0 and r.unknown == 0, f"{what}: nothing kept in the camera changed, only known functions")
    check(all(after.get(k) == v for k, v in before.items()), f"{what}: the raws are untouched")
    check(len(r.at) == script.count("\nat ") and all(a == b for a, b in r.at), f"{what}: every step leads where it should", r.at)
    log = "".join((card.read("FILMBACK/" + n) or b"").decode("latin-1") for n in ("LOG1.TXT", "LOG2.TXT"))
    check("runs off" not in log, f"{what}: every text fits", [x for x in log.splitlines() if "runs off" in x])
    r.shows = {m[0]: dict(re.findall(r"(\w+)=(\d+)", m[1])) for m in re.findall(r"^SHOW (\w+) (.*)$", r.text, re.M)}
    return r


def on_pc(i, *options):
    """The large copy that the computer makes: --view from the little picture in the raw, --large while developing."""
    out = tempfile.mktemp(dir=T)
    film = os.path.join(CARD, "FILMBACK/FILMS", FILM)
    if "--view" in options:
        subprocess.run([os.path.join(OUT, "fbdev"), film, small(i), out, *map(str, options)], check=True, capture_output=True)
    else:
        subprocess.run([os.path.join(OUT, "fbdev"), film, small(i), out + ".jpg", "--seed", str(key(100, i + 1)), "--large", out, *map(str, options)], check=True, capture_output=True)
    return open(out, "rb").read()


def picture(d, w=384, h=256):
    """Like that, as the screen should have it: 960 x 639."""
    y, cb, cr = (Image.frombytes("L", s, d[a:a + s[0] * s[1]]).resize((960, 639), Image.BILINEAR)
                 for s, a in (((w, h), 0), ((w // 2, h // 2), w * h), ((w // 2, h // 2), w * h * 5 // 4)))
    return np.asarray(Image.merge("YCbCr", (y, cb, cr)).convert("RGB")).astype(float)


def seen(name):
    return np.asarray(Image.open(os.path.join(T, name + ".png")).convert("RGB")).astype(float)[:639]


def far(a, b):
    """How different they are from a little farther away, where dots become colors: 0..255."""
    f = [np.asarray(Image.fromarray(x.clip(0, 255).astype(np.uint8)).resize((60, 40), Image.BOX)).astype(float) for x in (a, b)]
    return abs(f[0] - f[1]).mean()


def shot(name):
    return f"screen {T}/{name}.png\n"


def roll(n, developed=True):
    c = fresh_card()
    go(c, load_film(1, 36, True), "loading a film")
    go(c, shots(n) + "wait 900", "shooting")
    if developed:
        go(c, OPEN + f"press set\nwait 200\npress set\nuntil-file DCIM/ROLL0001/IMG_{n:04d}.JPG 90000\nwait 2500", "developing", "--first-number", n + 1)
    return c


def playback():
    c = roll(4)
    n = "--first-number", 5
    proofs = [c.read(f"FILMBACK/PROOFS/ROLL0001/IMG_{i:04d}.PRF") for i in range(1, 5)]
    check(all(p == on_pc(i) for i, p in enumerate(proofs)), "the large copies are, dot for dot, what the computer makes")
    r = go(c, LOOK + shot("p1") + "press right\nwait 1200\n" + shot("p2") + "press left 2\nwait 1200\n" + shot("p4") + "press wheel-down 9\nwait 1500\n" + shot("p1b")
           + "press menu\nwait 300\nat rolls_list\n", "leafing through", *n)
    check(r.heap == 0, "the memory is given back", r.heap)
    for name, i in ("p1", 0), ("p2", 1), ("p4", 3), ("p1b", 0):
        d = [far(seen(name), picture(proofs[k])) for k in range(4)]
        check(min(range(4), key=lambda k: d[k]) == i and d[i] < 6, f"{name}: it is that photo, in its colors", d)
    # one from before 0.5.0 is smaller; one is missing; one is broken
    out = np.frombuffer(proofs[1], np.uint8)
    y, cb, cr = out[:98304].reshape(256, 384), out[98304:122880].reshape(128, 192), out[122880:].reshape(128, 192)
    old = b"".join(np.asarray(Image.fromarray(x).resize(s, Image.BOX)).tobytes() for x, s in ((y, (240, 160)), (cb, (120, 80)), (cr, (120, 80))))
    c.put("FILMBACK/PROOFS/ROLL0001/IMG_0002.PRF", old)
    c.remove("FILMBACK/PROOFS/ROLL0001/IMG_0003.PRF")
    c.put("FILMBACK/PROOFS/ROLL0001/IMG_0004.PRF", b"rubbish" * 100)
    r = go(c, LOOK + "press right\nwait 1200\n" + shot("o2") + "press right\nwait 900\n" + shot("o3") + "press right\nwait 900\n" + shot("o4") + "press right\nwait 1200\n" + shot("o1")
           + "press trash\nwait 500", "older copies, none and a broken one", *n)
    check(r.heap == 0 and r.ours == 0, "the trash button closes it, memory and all", r.heap)
    check(far(seen("o2"), picture(proofs[1])) < 7, "an older, smaller copy fills the screen as well", far(seen("o2"), picture(proofs[1])))
    check(seen("o3").mean() < 8 and seen("o4").mean() < 8 and 0 < seen("o3").max(), "none or a broken one says so")
    check(far(seen("o1"), picture(proofs[0])) < 6, "and the next one is there again")
    # in and out, and the dial faster than the lab
    r = go(c, LOOK + "press menu\nwait 20\npress set\nwait 20\npress menu\nwait 30\npress set\nwait 1500\nat prints\n" + "press wheel-down\nwait 60\n" * 24 + "wait 1500\n" + shot("fast"), "in and out", *n)
    check(far(seen("fast"), picture(proofs[0])) < 6, "in and out and once around: the photo that it should be")
    for what, s in ("half a press", "half-press 300"), ("PLAY", "press play"), ("trash", "press trash"), ("the switch", "off"):
        for ms in 0, 200, 1500:
            r = go(c, OPEN + f"press right 1\npress set\nwait 200\npress set\nwait 200\npress set\nwait {ms}\n" + s + "\nwait 1500", f"{what} after {ms} ms", *n)
            check(r.heap == 0 or s == "off", f"{what} after {ms} ms: the memory is given back", r.heap)


def no_memory():
    # as much is taken as Canon could take: it says so, and goes on without
    c = roll(2)
    r = go(c, "memory-kb 100\n" + LOOK + shot("none") + "press right\nwait 500\npress menu\nwait 200\nat rolls_list\n", "no memory", "--first-number", 3)
    check(seen("none").mean() < 8 and 0 < seen("none").max(), "no memory: it says so")
    c = roll(2, False)
    go(c, "memory-kb 900\n" + OPEN + "press set\nwait 200\npress set\nuntil-file DCIM/ROLL0001/IMG_0002.JPG 90000\nwait 2500", "little memory", "--first-number", 3)
    check(len(c.names("DCIM/ROLL0001")) == 2 and len(c.read("FILMBACK/PROOFS/ROLL0001/IMG_0002.PRF") or b"") == 240 * 160 * 3 // 2, "with little memory it develops, with the smaller copies")


    setting(c, SHEET, 1)
    go(c, shots(1) + "wait 500\n" + load_film(1, 36, True), "a new roll", "--first-number", 3)
    r = go(c, shots(2) + "wait 500\nmemory-kb 1000\n" + OPEN + "press set\nwait 2500\nat contact\n" + shot("tight") + "press set\nwait 500\npress menu\nwait 200\nat home\n", "little memory for the sheet", "--first-number", 4)
    check(r.heap == 0 and not c.names("DCIM/ROLL0002") and seen("tight").max() > 100, "nothing is developed that nobody has seen", c.names("DCIM"))


def large_from_the_sheet():
    c = roll(3, False)
    setting(c, SHEET, 1)
    r = go(c, OPEN + "press set\nwait 4500\nat contact\npress right 2\npress set\nwait 1500\n" + shot("s2") + "press up 3\nwait 1800\n" + shot("s2up") + "press right\nwait 1500\n" + shot("s3")
           + "press left 5\nwait 1500\n" + shot("s1") + "press set\nwait 200\n" + shot("s1out") + "press right 3\nwait 300\n" + shot("button") + "press set\nwait 300\nat darkroom\n", "large from the contact sheet", "--first-number", 4)
    for name, i, more in ("s2", 1, ()), ("s2up", 1, ("--ev", 1)), ("s3", 2, ()), ("s1", 0, ()):
        e = far(seen(name), picture(on_pc(i, "--view", *more)))
        check(e < 6, f"{name}: the large picture is what the engine makes of it", e)
    check(far(seen("s1out"), seen("s1") / 2) < 12 and seen("s1out").mean() < seen("s1").mean() * .7, "left out, it is darker")
    check(State(c).rolls != [], "and it goes on from the last one")


def layer():
    c = roll(3)
    n = "--first-number", 4
    proofs = [c.read(f"FILMBACK/PROOFS/ROLL0001/IMG_{i:04d}.PRF") for i in range(1, 4)]
    r = go(c, LOOK + "show off\n", "the layer is off", *n)
    check(r.shows["off"]["layer"] == "1" and State(c).settings[LAYER] == 0, "off from the start: it is left alone", r.shows)
    IN = LOOK + "show in\n{}press right\nwait 1200\n{}press menu\nwait 200\nshow out\npress menu\nwait 200\npress trash\nwait 800\nshow closed\npress play\nwait 800\nshow play\n"
    for how, what, inside, out, heap, went in ((0, "works", 2, 1, 0, 3), (1, "refuses", 1, 1, 0, 0), (2, "had nothing there", 2, 2, 253, 3)):
        setting(c, LAYER, 1); setting(c, WENT, 0)
        r = go(c, IN.format(shot(f"l{how}a"), shot(f"l{how}b")), f"the layer {what}", "--photo-layer", how, *n)
        check([r.shows[k]["layer"] for k in ("in", "out")] == [str(inside), str(out)] and r.shows["play"]["layer"] == "1", f"the layer {what}: Canon gets it back", r.shows)
        check(int(r.shows["closed"]["heap"]) in range(heap, heap + 2) and State(c).settings[WENT] == went, f"the layer {what}: and the memory", (r.shows, State(c).settings[WENT]))
        for k, name in enumerate(("a", "b")):
            e = far(seen(f"l{how}{name}"), picture(proofs[k]))
            check(e < (3 if inside == 2 else 6), f"the layer {what}: the photo shows", e)
        a = seen(f"l{how}a")
        check((len(np.unique(a.reshape(-1, 3), axis=0)) > 5000) == (inside == 2), f"the layer {what}: in {'all' if inside == 2 else '16'} colors")
        go(c, LOOK + "press menu\nwait 200\npress menu\nwait 200\npress menu\nwait 200\nat home\npress right 1\npress set\nwait 100\nat setup\npress wheel-down 10\nwait 100\n" + shot(f"set{how}"), f"the layer {what}: the settings", "--photo-layer", how, *n)
        # twice in one go, and what closes it
        r = go(c, LOOK + "press menu\nwait 300\npress set\nwait 1200\nat prints\n" + shot(f"m{how}"), f"the layer {what}, twice", "--photo-layer", how, *n)
        check(far(seen(f"m{how}"), picture(proofs[0])) < 6, f"the layer {what}: again")
        for s in "half-press 300", "press play", "press trash", "off":
            for ms in 100, 1300:
                r = go(c, OPEN + f"press right 1\npress set\nwait 200\npress set\nwait 200\npress set\nwait {ms}\n{s}\nwait 1500\nshow then\n", f"the layer {what}, {s} after {ms} ms", "--photo-layer", how, *n)
                check(s == "off" or r.shows["then"]["layer"] == "1" or how == 2, f"the layer {what}, {s} after {ms} ms: it is Canon's", r.shows)
    # it never comes back: the camera goes on, and the next start knows
    setting(c, LAYER, 1); setting(c, WENT, 0)
    r = go(c, OPEN + "press right 1\npress set\nwait 200\npress set\nwait 200\npress set\nwait 8000\npress menu\nwait 800\npress play\nwait 800\nshow then\n", "the layer hangs", "--photo-layer", 3, *n)
    check(r.shows["then"]["play"] == "1", "the layer hangs: the buttons are the camera's again", r.shows)
    SETUP = OPEN + "press right 2\npress set\nwait 100\nat setup\npress wheel-down 10\nwait 100\n"
    go(c, SETUP + shot("said"), "the settings after it hung", "--photo-layer", 3, *n)
    r = go(c, LOOK + shot("after"), "after it hung", "--photo-layer", 3, *n)
    check(far(seen("after"), picture(proofs[0])) < 6, "after it hung: it is off, and everything works", far(seen("after"), picture(proofs[0])))
    # and from the contact sheet
    c = roll(2, False)
    setting(c, SHEET, 1); setting(c, LAYER, 1)
    r = go(c, OPEN + "press set\nwait 4500\npress right\npress set\nwait 1500\nshow in\n" + shot("ls") + "press set\nwait 300\n" + shot("lsout") + "press menu\nwait 300\nshow out\nat contact\npress info\npress set\nwait 300\nat darkroom\n", "the sheet on the layer", "--first-number", 3)
    check(r.shows["in"]["layer"] == "2" and r.shows["out"]["layer"] == "1" and far(seen("ls"), picture(on_pc(0, "--view"))) < 3 and seen("lsout").mean() < seen("ls").mean() * .7, "the contact sheet uses it as well", r.shows)


with ThreadPoolExecutor(os.cpu_count()) as ex:
    for job in [ex.submit(f) for f in (layer, playback, large_from_the_sheet, no_memory)]:
        job.result()
check.done()
