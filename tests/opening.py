#!/usr/bin/env python3
"""opening.py - the start picture: when Filmback opens, and when the camera
starts. The second one switches the screen on without anybody having pressed a
button. So here the virtual 5D also does the worst it could do then.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import re
import tempfile

import numpy as np
from PIL import Image

import photos
from rig import CLOSE, HERE, OPEN, OUT, Checks, State, fresh_card, hashes, load_film, run, setting, shots, small

photos.make()
check = Checks("opening")
WHEN, WENT = 45, 46                     # bytes of the settings
OPENING, STARTING, OFF = range(3)
FINE, TRYING, FAILED = range(3)
REPORT = "press info\nwait 200\npress wheel-down\npress set\nwait 3000\n"
folder = tempfile.TemporaryDirectory(prefix="fbshot-")
shot = os.path.join(folder.name, "screen.png")


def go(card, script, what, *options):
    """Runs a script and checks what must always hold."""
    before = hashes(card)
    r = run(card, script + "\nwait 1000", "--quiet", *options)
    after = hashes(card)
    check(not r.crashed, f"{what}: no crash", r.why)
    check(r.nvram == 0 and r.flash == 0 and r.unknown == 0, f"{what}: nothing kept in the camera changed, only known functions")
    check(r.stack >= 4096, f"{what}: half of every stack is left for Canon's functions", r.stack)
    check(all(after.get(k) == v for k, v in before.items()), f"{what}: the raws are untouched")
    check(len(r.at) == script.count("\nat ") and all(a == b for a, b in r.at), f"{what}: every step leads where it should", r.at)
    r.shows = {n: dict(zip(("display", "menu", "play", "ours", "buttons"), map(int, v))) for n, *v in
               re.findall(r"^SHOW (.+?) display=(\d) menu=(\d) play=(\d) ours=(\d) buttons=(\d+)", r.text, re.M)}
    return r


def dark(r, name):
    s = r.shows[name]
    return s["display"] == 0 and s["menu"] == 0 and s["play"] == 0


# ------------------------------------------------------- the picture itself
def in_file():
    """Its dots and colors, from app/look.c."""
    text = open(os.path.join(HERE, "..", "app", "look.c")).read()
    words = lambda name: [int(x, 0) for x in re.findall(r"\b(?:0x[0-9A-Fa-f]+|\d+)\b", text.split(name)[1].split("{")[1].split("}")[0])]
    p, rows = words("look_start["), []
    p.reverse()
    while len(rows) < 240:
        same, row = p.pop(), []
        while len(row) < 720:
            v = p.pop()
            row += [v & 15] * (v >> 4 or p.pop() + 16)
        assert len(row) == 720
        rows += [row] * same
    assert len(rows) == 240 and not p
    colors = []
    for w in words("look_start_palette["):
        y, u, v = (w >> 16 & 255) - 16, (w >> 8 & 255) - (w >> 7 & 256), (w & 255) - (w << 1 & 256)
        y, u, v = y * 255 / 219, u * 255 / 224, v * 255 / 224
        colors.append([y + 1.402 * v, y - .344 * u - .714 * v, y + 1.772 * u])
    return np.array(rows), np.clip(np.array(colors), 0, 255)


DOTS, COLORS = in_file()


def right(path):
    """Does this screenshot show it? It is 960 wide, so every fourth column is
    a dot of the 720, as it is, and the next one a mixture."""
    a = np.asarray(Image.open(path).convert("RGB")).astype(float)[1::3, ::4]
    return abs(a - COLORS[DOTS[:, ::3]]).max() < 3


check(len(np.unique(DOTS)) == 16, "all 16 colors are used")
check(DOTS[:, 0].max() == DOTS[0].max() == 0 and COLORS[0].max() < 2, "and it is black at the edges")

# ------------------------------------------------------ when Filmback opens
c = fresh_card()
r = go(c, f"wait 2500\npress trash\nwait 200\nshow picture\nscreen {shot}\nwait 500\nshow still\nwait 500\nat welcome\nshow after\npress menu\nwait 200\nat home\n"
          f"screen {shot}.home\n" + CLOSE + f"press trash\nwait 150\nat home\nscreen {shot}.again\nshow again", "the very first opening")
check(right(shot), "the start picture is on the screen, dot for dot")
check(all(r.shows[k]["ours"] == 1 for k in ("picture", "still", "after", "again")), "Filmback has the screen all the time", r.shows)
check(open(shot + ".home", "rb").read() == open(shot + ".again", "rb").read(), "the colors of the other screens are right after it, and it shows only once")
check(r.buttons == 0 and c.read("FILMBACK/START.DAT") is None, "no button reached Canon, and the start was a good one")
r = go(c, "wait 2500\n" + load_film(1, 36), "loading a film")

for b in "set menu info jump trash up down left right wheel-up wheel-down print zoom-in zoom-out".split():
    r = go(c, f"wait 2500\npress trash\nwait 150\npress {b}\nwait 100\nat home\nshow after", f"{b} during it")
    check(r.shows["after"]["ours"] == 1 and r.buttons == 0, f"{b} goes on to the first screen, and does nothing else", r.shows)
r = go(c, "wait 2500\npress trash\npress trash\nwait 150\nat home\nshow after", "trash twice, quickly")
check(r.shows["after"]["ours"] == 1, "who is in a hurry gets the first screen at once")
r = go(c, "wait 2500\npress trash\nwait 150\npress play\nwait 300\nshow play\nwait 1500\nshow later\npress play\nwait 200\n" + OPEN + "at home", "PLAY during it")
check(r.shows["play"]["play"] == 1 and r.shows["later"]["play"] == 1 and r.shows["later"]["ours"] == 0, "PLAY always plays", r.shows)
r = go(c, "wait 2500\npress trash\nwait 150\nhalf-press\nwait 100\nshow dark\nwait 1500\nshow later\n" + OPEN + "at home", "the shutter button half down during it")
check(dark(r, "dark") and dark(r, "later"), "the camera comes first: the screen is dark, and stays dark", r.shows)

# (photos already on the card, and one that is taken while the picture shows)
number = 1
for review in (0, 2):
    r = go(c, f"wait 2500\npress trash\nwait 150\nshoot {small(0)}\nwait 100\nshow dark\nwait 200\nshow shot\nwait 1200\nshow later\nwait 1500\n" + OPEN + "at home\nshow open", f"a photo during it, looked at for {review} s",
           "--review", review, "--first-number", number)
    number += 1
    check(dark(r, "dark") and r.shows["shot"] == r.shows["later"] and r.shows["shot"]["ours"] == 0 and r.shows["shot"]["display"] == (review > 0) and r.shows["open"]["ours"] == 1,
          f"a photo during it, looked at for {review} s: the photo comes first", r.shows)
for late in (1, 200, 700, 1500):        # until Canon says that there is a new photo
    r = go(c, "wait 2500\n" + shots(3, wait=60) + "press trash\nwait 900\nshow picture\nwait 600\nat home\nshow home\nwait 1500", f"right after three photos, {late} ms late",
           "--first-number", number, "--photo-ms", late)
    number += 3
    check(r.shows["picture"]["ours"] == 1 and r.shows["home"]["ours"] == 1, f"right after three photos, {late} ms late: it opens as always", r.shows)
r = go(c, "wait 2500\n" + OPEN + CLOSE + "wait 500", "looking at the roll", "--first-number", number)
check(sum(x["frames"] for x in State(c).rolls) == 14, "and all fourteen frames are there", State(c).rolls)

for ms in (1, 400, 1000, 1800):
    r = go(c, f"wait 2500\npress trash\nwait {ms + 250}\nscreen {shot}\nshow picture\nwait 1100\nat home\nshow home", f"a menu that takes {ms} ms", "--menu-ms", ms)
    check(right(shot) and r.shows["home"]["ours"] == 1, f"a menu that takes {ms} ms to open is waited for", r.shows)

r = go(c, "wait 2500\npress trash\nwait 300\noff", "switching off during it")
r = go(c, "wait 2500\n" + OPEN + "at home", "and on again")
r = go(c, "wait 2500\npress trash\nwait 300\nbattery", "the battery out during it")
r = go(c, "wait 2500\n" + OPEN + "at home", "and in again")

# -------------------------------------------------------------- the setting
SETUP = OPEN + "at home\npress wheel-down 2\npress set\nwait 100\nat setup\npress wheel-down 11\nwait 100\n"
c = fresh_card()
go(c, "wait 2500\n" + load_film(1, 36, True), "loading a film")
for step, (presses, want) in enumerate((("press set", STARTING), ("press right", OFF), ("press left 2", OPENING), ("press left", OFF))):
    go(c, "wait 5000\n" + SETUP + presses + "\nwait 300\n" + CLOSE, f"the setting, step {step + 1}")
    check(State(c).settings[WHEN] == want and State(c).settings[WENT] == FINE, f"the setting, step {step + 1}", State(c).settings[44:48])
r = go(c, "wait 2500\npress trash\nwait 150\nat home\nshow home", "without the picture")
check(r.shows["home"]["ours"] == 1, "switched off, the first screen is there at once")
r = go(c, "wait 2500\npress trash\npress set\npress set\npress wheel-up\nwait 900\nat home\nshow home", "buttons while the screen comes on", "--menu-ms", 300)
check(r.shows["home"]["ours"] == 1 and r.buttons == 0, "buttons pressed while the screen comes on never reach Canon's menu", r.shows)
r = go(c, "wait 2500\npress trash\npress play\nwait 700\nshow play", "PLAY while the screen comes on", "--menu-ms", 300)
check(r.shows["play"]["play"] == 1 and r.shows["play"]["ours"] == 0, "PLAY while the screen comes on plays", r.shows)
setting(c, WHEN, 77)
r = go(c, "wait 2500\n" + OPEN + "at home", "a value nobody knows")

# -------------------------------------------------- when the camera starts
UP = 700        # Filmback is up so much later than the first starter was, in ms
ON = f"wait {1300 + UP}\nshow on\nscreen {shot}\n"
c = fresh_card()
go(c, "wait 2500\n" + load_film(1, 36, True), "loading a film")
setting(c, WHEN, STARTING)
setting(c, 7, 1)                        # a full roll says nothing here; full.py is about that
for n, more in enumerate(("the first time", "the second", "the third")):
    r = go(c, ON + "wait 2000\nshow after", f"at the start, {more}")
    check(r.shows["on"]["ours"] == 1 and right(shot), f"at the start, {more}: the picture shows", r.shows["on"])
    check(dark(r, "after") and r.buttons == 0, f"at the start, {more}: then the screen is dark again", r.shows["after"])
    check(c.read("FILMBACK/START.DAT") is None and State(c).settings[WHEN:WENT + 1] == bytes([STARTING, FINE]), f"at the start, {more}: it was a good start", State(c).settings[44:48])
    count = State(c).count
    check(c.read("FILMBACK/PREVIOUS.BIN") == c.read("FILMBACK/FILMBACK.BIN"), f"at the start, {more}: the version is kept, as after any second good start")
r = go(c, ON + "wait 2000", "at the start, the fourth time")
check(State(c).count == count, "once this version is kept, a start writes nothing more than before", (count, State(c).count))
r = go(c, ON + "wait 2000\npress trash\nwait 150\nat home\nshow home", "opening after it")
check(r.shows["home"]["ours"] == 1, "then Filmback opens without another picture")

for b in "trash menu".split():
    r = go(c, ON + f"press {b}\nwait 200\nat home\nshow home\n" + CLOSE + "show closed", f"{b} during that")
    check(r.shows["home"]["ours"] == 1 and dark(r, "closed") and r.buttons == 0, f"{b} during that opens Filmback", r.shows)
for b in "set info jump up wheel-up wheel-down print zoom-in".split():
    r = go(c, ON + f"press {b}\nwait 200\nshow dark\nwait 1500\nshow later", f"{b} during that")
    check(r.shows["on"]["ours"] == 1 and dark(r, "dark") and dark(r, "later") and r.buttons == 0, f"{b} during that ends it, and does nothing else", r.shows)
r = go(c, ON + "press play\nwait 200\nshow play\nwait 1500\nshow later", "PLAY during that")
check(r.shows["play"]["play"] == r.shows["later"]["play"] == 1 and r.shows["play"]["ours"] == 0, "PLAY during that plays", r.shows)
r = go(c, ON + "half-press 500\nwait 100\nshow dark\nwait 1500\nshow later\npress trash\nwait 200\nat home", "the shutter button half down during that")
check(dark(r, "dark") and dark(r, "later"), "the shutter button half down during that: the camera comes first", r.shows)
setting(c, 5, 1)                        # MENU opens Canon's menu
r = go(c, ON + "press menu\nwait 400\nshow canon\npress menu\nwait 200\nshow dark", "MENU during that, for Canon's menu")
check(r.shows["canon"]["menu"] == 1 and r.shows["canon"]["ours"] == 0 and dark(r, "dark"), "MENU during that opens Canon's menu, if it should", r.shows)
setting(c, 5, 0)

# somebody is quicker: no picture, and nothing in the way
r = go(c, "wait 500\npress play\nwait 1500\nshow play\nwait 1500\nshow later", "PLAY before it")
check(r.shows["play"]["play"] == r.shows["later"]["play"] == 1 and r.shows["later"]["ours"] == 0, "PLAY before it: it stays away", r.shows)
r = go(c, "wait 700\npress menu\nwait 600\nshow menu\nwait 1500\nshow later", "MENU before it")
check(r.shows["menu"]["menu"] == 1 and r.shows["later"]["menu"] == 1 and r.shows["later"]["ours"] == 0, "Canon's menu before it: it stays away", r.shows)
r = go(c, "half-press 5000\nwait 5000\nshow dark\npress trash\nwait 200\nat home\nshow home", "woken with the shutter button")
check(dark(r, "dark") and r.shows["home"]["ours"] == 1 and c.read("FILMBACK/START.DAT") is None, "woken with the shutter button: no picture, and nothing else is different", r.shows)
r = go(c, "half-press 9000\nwait 2200\npress trash\nwait 700\nhalf-press 1\nwait 300\npress trash\nwait 2000\nat home\nshow home", "a button while the shutter button is still down")
check(r.shows["home"]["ours"] == 1, "a button while the shutter button is still down isn't lost for long", r.shows)

number = 1
for review in (0, 2):
    for first in range(300, 2700 + UP, 160):
        r = go(c, f"wait {first}\n" + shots(4, wait=220) + "wait 300\nshow after\nwait 3500\nshow later\npress trash\nwait 200\nat home\nshow home",
               f"four photos from {first} ms on, looked at for {review} s", "--review", review, "--first-number", number)
        number += 4
        # (the last one can be over before Filmback is up and sees anything of it)
        check((r.shows["after"]["menu"] == 0 or first + 660 < 1000 + UP) and dark(r, "later") and r.shows["home"]["ours"] == 1 and c.read("FILMBACK/START.DAT") is None,
              f"four photos from {first} ms on, looked at for {review} s: they come first", r.shows)
r = go(c, "wait 2500\n" + CLOSE + "wait 3000", "the roll after that", "--first-number", number)
s = State(c)
check(sum(x["frames"] for x in s.rolls) == number - 1, "and none of them is missing", (number, s.rolls))

# ------------------------------------------------ ... and Canon is different
for ms in (1, 400, 1000, 2500):
    r = go(c, f"wait {ms + 1300 + UP}\nscreen {shot}\nshow on\nwait {ms + 1700}\nshow after", f"at the start, a menu that takes {ms} ms", "--menu-ms", ms)
    check(right(shot) and dark(r, "after") and c.read("FILMBACK/START.DAT") is None, f"at the start, a menu that takes {ms} ms is waited for, and closed", r.shows)
r = go(c, "wait 7000\nshow canon\npress menu\nwait 5500\nshow dark\npress trash\nwait 300", "at the start, a menu that takes 5 s", "--menu-ms", 5000)
check(r.shows["canon"]["menu"] == 1 and r.shows["canon"]["ours"] == 0 and dark(r, "dark") and c.read("FILMBACK/START.DAT") is None,
      "at the start, a menu that takes 5 s is left to Canon", r.shows)


def ready(new=False, other=None):
    """A card that asks for it. new: this version has never started before."""
    c = fresh_card()
    run(c, "wait 2700\n" + load_film(1, 36, True), "--quiet")
    if not new:
        run(c, "wait 2700", "--quiet")
    if other:
        c.put("FILMBACK/PREVIOUS.BIN", os.path.join(OUT, other))
    setting(c, WHEN, STARTING)
    return c


for how, end, what in (("--menu-hangs", "", "the camera hangs"), ("--menu-sticks", "press trash\npress menu 3\npress set\nwait 500\nshow stuck\nbattery", "the menu never closes again")):
    c = ready()
    r = go(c, "wait 6000\n" + end, what, how)
    check(r.dead == 1 and c.read("FILMBACK/START.DAT") is not None, f"{what}: that start didn't finish")
    r = go(c, "wait 4000\nshow plain\npress trash\nwait 300", f"{what}: the next start", how)
    check(dark(r, "plain") and r.buttons == 1 and r.ours == 0, f"{what}: the next start is a plain 5D")
    r = go(c, "wait 4000\nshow dark\n" + SETUP + "show home\npress menu\nwait 100\n" + REPORT, f"{what}: the one after that", how)
    check(dark(r, "dark") and r.shows["home"]["ours"] == 1 and State(c).settings[WHEN:WENT + 1] == bytes([OPENING, FAILED]),
          f"{what}: then Filmback is back, and waits until it is opened", (r.shows, State(c).settings[44:48]))
    d = (c.read("FILMBACK/REPORT.TXT") or b"").decode("latin-1")
    check("a start with the start picture failed" in d.partition("ROLLS")[0], f"{what}: the report says so", d[:900])
    check("LOG" in d and "runs off" not in d, f"{what}: every text fits the screen")
    r = go(c, "wait 4000\nshow dark\npress trash\nwait 300\nshow picture\nwait 1000\nat home", f"{what}: and from then on", how)
    check(dark(r, "dark") and r.shows["picture"]["ours"] == 1 and c.read("FILMBACK/START.DAT") is None, f"{what}: from then on all is well", r.shows)
    go(c, "wait 4000\n" + SETUP + "press set\nwait 300\n" + CLOSE, f"{what}: asking for it again")
    check(State(c).settings[WHEN:WENT + 1] == bytes([STARTING, FINE]), f"{what}: it can be asked for again")
    r = go(c, ON + "wait 2000\nshow after", f"{what}: and this time it works")
    check(right(shot) and dark(r, "after"), f"{what}: and this time it works", r.shows)

    # the same with an older version to fall back on, that knows nothing of this
    c = ready(True, "good1.BIN")
    go(c, "wait 6000\n" + end, f"{what}, with an older version", how)
    check(State(c).settings[WENT] == TRYING, f"{what}, with an older version: there is a word for later", State(c).settings[44:48])
    go(c, "wait 4000", f"{what}, with an older version: a plain start", how)
    go(c, "wait 4000", f"{what}, with an older version: the older version", how)
    check((c.read("STUB.TXT") or b"").startswith(b"good 1 started"), f"{what}, with an older version: it is used", c.read("STUB.TXT"))
    c.remove("FILMBACK/START.DAT")      # as the help says, for another try
    r = go(c, "wait 4000\nshow dark\n" + OPEN + "at home", f"{what}, with an older version: another try", how)
    check(dark(r, "dark") and State(c).settings[WHEN:WENT + 1] == bytes([OPENING, FAILED]) and c.read("FILMBACK/START.DAT") is None,
          f"{what}, with an older version: another try doesn't run into it again", (r.shows, State(c).settings[44:48]))

# switched off, or the battery out, at any moment of it
for new in (True, False):
    for at in range(700, 3300, 100):
        for how in ("off 200", "battery"):
            c = ready(new)
            what = f"{how} {at} ms after the {'first' if new else 'third'} start with it"
            go(c, f"wait {at}\n{how}", what)
            for k in range(2):          # a start that was cut off costs the next one Filmback
                r = go(c, "wait 4500\n" + OPEN + "show home", f"{what}: start {k + 1}")
                if r.shows["home"]["ours"]:
                    break
            check(r.shows["home"]["ours"] == 1 and State(c).ok and c.read("FILMBACK/START.DAT") is None, f"{what}: Filmback is back", r.shows)
            c.close()
check.done()
