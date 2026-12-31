#!/usr/bin/env python3
"""app.py - Filmback itself, used the way people use it, in the virtual 5D.

Every check also looks at what must always hold: nothing crashes, nothing
kept in the camera changes, no raw changes, and no memory stays taken. A write
to memory that isn't Filmback's counts as a crash (vcam/canon.c, may_write).

GPL-2.0-or-later. Part of Filmback.
"""
import glob
import os
import shutil
import subprocess
import sys

from io import BytesIO

import numpy as np
from PIL import ExifTags, Image

import photos
from rig import (CARD, CLOSE, DEVELOP, OPEN, OUT, PHOTOS, Card, Checks, State, fresh_card, hashes, key, load_film, picture, run,
                 shots, small, symbols)

check = Checks("app")
photos.make()
LINEN, HONEY = "PORTR400.FLM", "GOLD200.FLM"


def go(card, script, what, *options, keep=True, tail="wait 300"):
    """Runs a script and checks what must always hold."""
    before = hashes(card)
    r = run(card, "wait 2500\n" + script + "\n" + tail, "--quiet", *options)
    after = hashes(card)
    check(not r.crashed, f"{what}: no crash", r.why)
    check(r.nvram == 0 and r.flash == 0, f"{what}: nothing kept in the camera changed")
    check(r.unknown == 0, f"{what}: only known Canon functions are called")
    check(r.stack >= 4096, f"{what}: half of every stack is left for Canon's functions", r.stack)
    if keep:
        check(all(after.get(k) == v for k, v in before.items()), f"{what}: the raws are untouched")
    check(len(r.at) == script.count("\nat ") and all(a == b for a, b in r.at), f"{what}: every step leads where it should", r.at)
    return r


def wait_for_prints(folder, name, ms=120000):
    return f"until-file DCIM/{folder}/{name}.JPG {ms}\nwait 1500\n"


def as_on_pc(data, i, film):
    """Is this print of photo i, dot for dot, what the computer makes?"""
    out = os.path.join(OUT, "pc.jpg")
    subprocess.run([os.path.join(OUT, "fbdev"), os.path.join(CARD, "FILMBACK/FILMS", film), small(i), out,
                    "--seed", str(key(100, i + 1))], check=True, capture_output=True)
    a, b = picture(data or b""), picture(open(out, "rb").read())
    return a is not None and a.shape == b.shape and (a == b).all()


def thumbnail(data):
    """The size of the small picture inside a print, or None."""
    at, n = (Image.open(BytesIO(data)).getexif().get_ifd(ExifTags.IFD.IFD1).get(k) for k in (0x201, 0x202))
    return Image.open(BytesIO(data[at + 12:at + 12 + n])).size if at and n else None


def started(down=1, length=36):
    """A card with a film loaded."""
    c = fresh_card()
    go(c, load_film(down, length, True), "loading a film")
    return c


# ------------------------------------------------------- the first start
c = fresh_card()
r = go(c, "", "a first start")
check(r.display == 0 and r.heap == 0, "a first start leaves the screen dark and the memory free", f"heap {r.heap}")
check(c.read("FILMBACK/START.DAT") is None, "a first start counts as a good one")
check(State(c).ok, "a first start writes the state")
check(c.read("FILMBACK/PREVIOUS.BIN") is None, "one good start is not enough to keep a version")
go(c, "", "a second start")
check(c.read("FILMBACK/PREVIOUS.BIN") == c.read("FILMBACK/FILMBACK.BIN"), "after two good starts the version is kept")

s = fresh_card()                        # ten seconds are not enough for this one
os.makedirs(s.path("DCIM/100EOS5D"))
for i in range(1500):
    open(s.path(f"DCIM/100EOS5D/IMG_{i + 1:04d}.JPG"), "wb").close()
go(s, "wait 45000", "a slow card with 1500 photos", "--card-us", 160000)
check(s.read("FILMBACK/START.DAT") is None, "a slow, full card doesn't look like a failed start")
s.close()

# ---------------------------------------------------------------- buttons
r = go(c, OPEN, "opening")
check(r.display == 1 and r.ours == 1 and r.buttons == 0, "the trash button opens Filmback")
r = go(c, OPEN + CLOSE, "opening and closing")
check(r.display == 0 and r.menu == 0 and r.buttons == 0, "and closes it again")
r = go(c, "press menu\nwait 1500", "MENU")
check(r.ours == 1, "MENU opens Filmback too")
go(c, "press menu\nwait 1500\npress menu\nwait 300", "past the welcome")
r = go(c, "press menu\nwait 1500\npress menu\nwait 900", "MENU twice")
check(r.menu == 1 and r.ours == 0, "MENU on the first screen goes on to Canon's menu")
r = go(c, "press menu\nwait 1500\npress menu\nwait 900\npress menu\nwait 500", "MENU three times")
check(r.display == 0, "and Canon's menu closes as always")
r = go(c, "press play\nwait 300\npress trash\nwait 500", "erasing in playback")
check(r.play == 1 and r.ours == 0 and r.buttons == 2, "in playback the trash button is Canon's")
r = go(c, OPEN + "press play\nwait 600", "PLAY")
check(r.play == 1 and r.ours == 0, "PLAY always plays")
r = go(c, "press set\npress info\npress up\npress wheel-up 3\nwait 200", "shooting")
check(r.buttons >= 6 and r.display == 0, "while shooting, every other button is Canon's", f"{r.buttons}")
r = go(c, "press trash 9\nwait 1500", "hammering the trash button")
r = go(c, "press menu 12\nwait 1500", "hammering MENU")
r = go(c, f"shoot {small(0)}\nwait 300\npress trash\nwait 600", "the picture after a shot", "--review", 4)
check(r.ours == 0 and r.buttons == 1, "while a new photo is shown, the trash button is Canon's")

# --------------------------------------------------------- a normal roll
c = started(1, 12)
s = State(c)
check(len(s.rolls) == 1 and s.rolls[0]["film"] == HONEY and s.rolls[0]["length"] == 12, "a film is loaded", s.rolls)
r = go(c, shots(5) + "wait 1000\n" + OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0005"), "a roll of five")
check(c.names("DCIM/ROLL0001") == [f"FB_{i:04d}.JPG" for i in range(1, 6)], "five prints", c.names("DCIM/ROLL0001"))
check(r.heap == 0, "developing gives its memory back", f"{r.heap} KB")
s = State(c).roll(1)
check(s["is_"] == 3 and s["prints"] == 5 and s["failed"] == 0 and s["done"] == key(100, 5), "the roll is done", s)
check(len(c.names("FILMBACK/PROOFS/ROLL0001")) == 5, "a small copy of each")
for i in range(5):
    cam = c.read(f"DCIM/ROLL0001/FB_{i + 1:04d}.JPG")
    check(as_on_pc(cam, i, HONEY), f"print {i + 1} is, dot for dot, what the computer makes")
    check(thumbnail(cam) == (160, 108), f"print {i + 1} has a thumbnail", thumbnail(cam))
check(b"Gold 200" in cam[:4096] and b"Roll 1, frame 5" in cam[:4096] and b"Canon EOS 5D" in cam[:4096], "the print says what it is")

# printing it again on another film, and deleting prints
r = go(c, OPEN + "press right 1\npress set\nwait 200\npress set\nwait 200\npress wheel-down\npress set\nwait 200\n"
          "press up\npress set\nwait 400\npress menu\nwait 200", "the same roll on another film")
s = State(c)
check(len(s.rolls) == 2 and s.roll(2)["is_"] == 2 and s.roll(2)["film"] == LINEN, "a second roll of the same photos waits", s.rolls)
first = hashes(c, ".JPG")
r = go(c, OPEN + "press set\n" + wait_for_prints("ROLL0002", "FB2_0005"), "developing it")
now = hashes(c, ".JPG")
check(len(now) == 10 and all(now[k] == v for k, v in first.items()), "both sets of prints are there")
check(c.names("DCIM/ROLL0002") == [f"FB2_{i:04d}.JPG" for i in range(1, 6)], "and no two of them have the same name", c.names("DCIM/ROLL0002"))
r = go(c, OPEN + "press right 1\npress set\nwait 200\npress down\npress set\nwait 200\npress set\nwait 400\nshow looking", "looking at prints")
check(r.ours == 1, "the prints can be looked at")
r = go(c, OPEN + "press right 1\npress set\nwait 200\npress down\npress set\nwait 200\npress down 2\npress set\nwait 200\npress set\nwait 2500",
       "deleting prints")
check(c.names("DCIM/ROLL0001") == [] and len(c.names("DCIM/ROLL0002")) == 5 and c.names("FILMBACK/PROOFS/ROLL0001") == [],
      "only that roll's prints are gone", c.names("DCIM/ROLL0001"))
r = go(c, OPEN + "press right 1\npress set\nwait 200\npress set\nwait 200\npress down 2\npress set\nwait 200\npress down\nwait 1500", "thinking better of it")
check(len(c.names("DCIM/ROLL0002")) == 5, "one press deletes nothing")

# ---------- where nobody knows what a Canon function returns: the other answer
c = fresh_card()
os.rename(c.path("FILMBACK/FILMS/" + HONEY), c.path("FILMBACK/FILMS/My golden film.flm"))
c.put("FILMBACK/FILMS/ORDER.TXT", b"pro400h.flm\r\nMY GOLDEN FILM.FLM\r\n")
r = go(c, load_film(2, 36, True), "odd answers: loading a film", "--odd")
s = State(c)
check(len(s.rolls) == 1 and s.rolls[0]["film"] == "ACROS100.FLM", "odd answers: ORDER.TXT leaves the rest by name", s.rolls)
r = go(c, OPEN + "press set\nwait 200\npress wheel-up 1\npress set\nwait 300\n" + CLOSE, "a film with a long name", "--odd")
r = go(c, shots(3) + "wait 1000\n" + OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0003"), "odd answers: a roll", "--odd")
s = State(c).roll(1)
check(s["is_"] == 3 and s["prints"] == 3, "odd answers: a roll is developed all the same", s)
r = go(c, OPEN + "press right 1\npress set\nwait 200\npress set\nwait 200\npress down 2\npress set\nwait 200\npress set\nwait 2500", "odd answers: deleting prints", "--odd")
check(c.names("DCIM/ROLL0001") == [], "odd answers: the prints can be deleted", c.names("DCIM/ROLL0001"))

# ... and whether the top of a file can be written again. A print's thumbnail
# goes there last, and whatever comes of that, the print must be whole.
for back, what, given_up in ((1, "is refused", 0), (2, "cuts off the rest", 1), (3, "goes to the end", 1)):
    c = started(1, 12)
    r = go(c, shots(3) + "wait 1000\n" + OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0003"), f"going back {what}", "--go-back", back)
    s = State(c)
    check(s.roll(1)["prints"] == 3 and s.roll(1)["failed"] == 0 and s.settings[44] == given_up, f"going back {what}: the roll is done", s.roll(1))
    for i in range(3):
        cam = c.read(f"DCIM/ROLL0001/FB_{i + 1:04d}.JPG")
        check(as_on_pc(cam, i, HONEY) and thumbnail(cam) is None, f"going back {what}: print {i + 1} is whole, without a thumbnail")
    c.close()

# --------------------------------------------------- which photo is where
c = started(1, 12)
go(c, shots(14) + "wait 1500\n" + OPEN + "wait 300\n" + CLOSE, "fourteen frames on rolls of twelve")
s = State(c)
check(len(s.rolls) == 2 and s.roll(1)["is_"] == 2 and s.roll(1)["to"] == key(100, 12) and s.roll(2)["frames"] == 2,
      "a full roll makes way for the next", s.rolls)
r = go(c, OPEN + DEVELOP + wait_for_prints("ROLL0002", "FB_0014", 200000), "developing both")
check(len(c.names("DCIM/ROLL0001")) == 12 and c.names("DCIM/ROLL0002") == ["FB_0013.JPG", "FB_0014.JPG"], "each in its own folder")

c = fresh_card()                        # photos from before Filmback
for i in range(3):
    c.put(f"DCIM/100EOS5D/IMG_{i + 1:04d}.CR2", small(i))
go(c, load_film(0, 36, True), "a card with photos on it", "--first-number", 4)
go(c, shots(2) + OPEN + CLOSE, "shooting on", "--first-number", 4)
s = State(c).roll(1)
check(s["frames"] == 2 and s["from_"] == key(100, 3), "a roll starts after the photos that were there", s)

c = fresh_card()                        # ... which can go on the roll as well
for i in range(3):
    c.put(f"DCIM/100EOS5D/IMG_{i + 1:04d}.CR2", small(i))
go(c, OPEN + "press set\nwait 200\npress set\nwait 1300\npress up\npress set\nwait 100\npress down\npress set\nwait 1000\n" + CLOSE, "starting with them")
s = State(c).roll(1)
check(s and s["frames"] == 3 and s["from_"] == 0, "photos that were there can start a roll", s)

c = started(1, 36)
go(c, "adobe 1\n" + shots(2) + "new-folder\n" + shots(2) + "adobe 0\n" + shots(1) + "wait 1000\n" + OPEN + DEVELOP
   + "until-file DCIM/ROLL0001/101F0003.JPG 60000\nwait 1500", "Adobe RGB names and a new folder")
check(c.names("DCIM/ROLL0001") == ["101F0001.JPG", "101F0002.JPG", "101F0003.JPG", "_FB_0001.JPG", "_FB_0002.JPG"],
      "no print overwrites another", c.names("DCIM/ROLL0001"))

c = started(1, 36)
go(c, shots(5), "five shots")
c.remove("DCIM/100EOS5D/IMG_0003.CR2")
go(c, OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0005"), "one erased since", "--first-number", 6)
check(len(c.names("DCIM/ROLL0001")) == 4 and State(c).roll(1)["is_"] == 3, "an erased photo is no trouble")

c = started(1, 36)                      # RAW + JPEG, with the prints beside the raws
canon_jpeg = b"\xff\xd8canon's own" + bytes(5000)
open(os.path.join(OUT, "canon.jpg"), "wb").write(canon_jpeg)
go(c, OPEN + "press wheel-down 2\npress set\nwait 200\npress wheel-down 6\npress set\nwait 300\npress trash\nwait 500", "prints beside the raws")
go(c, f"shoot {small(0)} {OUT}/canon.jpg\nwait 300\nshoot {small(1)}\nwait 1000\n" + OPEN + DEVELOP + "until-file DCIM/100EOS5D/IMG_0002.JPG 60000\nwait 1500",
   "RAW + JPEG")
check(c.read("DCIM/100EOS5D/IMG_0001.JPG") == canon_jpeg, "the camera's own JPEG is never replaced")
check(picture(c.read("DCIM/ROLL0001/FB_0001.JPG") or b"") is not None, "that print goes to the roll's folder instead")
check(picture(c.read("DCIM/100EOS5D/IMG_0002.JPG") or b"") is not None, "the other one sits beside its raw")

# ------------------------------------------------------- developing goes on
c = started(1, 36)
go(c, shots(6), "six shots")
r = go(c, OPEN + "press set\nwait 1500\nat darkroom\n" + CLOSE, "asked about falling asleep", "--first-number", 7)
check(not c.names("DCIM/ROLL0001"), "a long job waits for an answer")
r = go(c, OPEN + "press set\nwait 200\npress menu\nwait 600", "MENU as the answer", "--first-number", 7)
check(r.menu == 1 and r.ours == 0 and not c.names("DCIM/ROLL0001"), "MENU opens Canon's menu, where the setting is", (r.menu, r.ours))
r = go(c, OPEN + DEVELOP + "until-file DCIM/ROLL0001/FB_0002.JPG 60000\nwait 150\n" + f"shoot {small(3)}\nwait 4000\nshow away\n" + OPEN
       + wait_for_prints("ROLL0001", "FB_0006"), "taking a photo in the middle", "--first-number", 7)
check("SHOW away display=0" in r.text, "the photo comes first: the screen is off")
check(len(c.names("DCIM/ROLL0001")) == 6 and all(picture(c.read("DCIM/ROLL0001/" + n)) is not None for n in c.names("DCIM/ROLL0001")),
      "then developing goes on where it was", c.names("DCIM/ROLL0001"))
check(len(c.names("DCIM/100EOS5D")) == 7, "and the new photo is there")

c = started(1, 36)
go(c, shots(6), "six shots")
go(c, OPEN + DEVELOP + "until-file DCIM/ROLL0001/FB_0002.JPG 60000\npress set\nwait 100\npress set\nwait 1500", "stopping")
n = len(c.names("DCIM/ROLL0001"))
check(2 <= n < 6 and State(c).roll(1)["is_"] == 2, "stopping keeps the finished prints", n)
check(all(picture(c.read("DCIM/ROLL0001/" + x)) is not None for x in c.names("DCIM/ROLL0001")), "and leaves no half ones")
go(c, OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0006"), "going on later")
check(len(c.names("DCIM/ROLL0001")) == 6 and State(c).roll(1)["is_"] == 3, "the rest is developed later")
stayed = State(c).settings[47]
check(stayed >= 3, "it remembers how many frames the camera stayed on for", stayed)
go(c, load_film(1, 36), "a new film", "--first-number", 7)
go(c, shots(stayed) + "wait 800\n" + OPEN + "press set\n" + wait_for_prints("ROLL0002", f"FB_{6 + stayed:04d}"), "the next roll", "--first-number", 7)
check(len(c.names("DCIM/ROLL0002")) == stayed, "and doesn't ask again for as many", c.names("DCIM/ROLL0002"))

r = go(c, shots(4) + "wait 500\n" + OPEN + "wait 200\nwait 100000\nshow late", "leaving it open", "--auto-off", 60, "--first-number", 7)
check(r.dead == 1, "left alone, the camera falls asleep as always")
c = started(1, 36)
go(c, "".join(f"shoot {PHOTOS}/full.cr2\nwait 200\n" for _ in range(3)), "three full-size shots")
r = go(c, OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0003", 90000), "developing for longer than that", "--auto-off", 30, "--first-number", 4)
n = len([x for x in c.names("DCIM/ROLL0001") if picture(c.read("DCIM/ROLL0001/" + x)) is not None])
check(r.dead == 1 and 0 < n < 3 and State(c).settings[37] == 0 and State(c).settings[38] == 1, "while it develops as well, unless told otherwise", (n, State(c).settings[36:40]))
go(c, OPEN + "wait 500\npress wheel-down 3\npress set\nwait 200\npress wheel-down 9\npress set\nwait 500\n" + CLOSE, "telling it otherwise", "--first-number", 4)
check(State(c).settings[37] == 1, "staying awake is switched on")
r = go(c, OPEN + "press set\n" + wait_for_prints("ROLL0001", "FB_0003", 90000), "going on", "--auto-off", 20, "--first-number", 4)
check(r.dead == 0 and len(c.names("DCIM/ROLL0001")) == 3 and State(c).settings[38] == 0, "now it stays awake, and the roll is finished", c.names("DCIM/ROLL0001"))
p = picture(c.read("DCIM/ROLL0001/FB_0001.JPG"))
check(p is not None and p.shape == (2912, 4368, 3), "a print has all 12.7 megapixels")

# --------------------------------------------------------------- bad files
c = started(1, 36)
go(c, shots(7), "seven shots")
raw = lambda n: c.path(f"DCIM/100EOS5D/IMG_{n:04d}.CR2")
d = bytearray(open(raw(2), "rb").read())
open(raw(2), "wb").write(d[:len(d) // 2])                       # cut short
open(raw(3), "wb").write(b"")                                   # empty
open(raw(4), "wb").write(os.urandom(300000))                    # rubbish
d = bytearray(open(raw(5), "rb").read()); d[-200000:-199000] = os.urandom(1000); open(raw(5), "wb").write(d)
d = bytearray(open(raw(6), "rb").read()); d[0:400] = bytes(400); open(raw(6), "wb").write(d)
r = go(c, OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0007"), "damaged raws")
s = State(c).roll(1)
check(s["is_"] == 3 and s["prints"] + s["failed"] == 7 and s["failed"] >= 4, "damaged raws are left out, the others are developed", s)
check(picture(c.read("DCIM/ROLL0001/FB_0007.JPG") or b"") is not None and picture(c.read("DCIM/ROLL0001/FB_0001.JPG") or b"") is not None, "the good ones are fine")
SAVE = OPEN + "press info\nwait 200\npress wheel-down\npress set\nwait 4000"
go(c, SAVE, "a report the next day", "--first-number", 8)
d = (c.read("FILMBACK/REPORT.TXT") or b"").decode("latin-1")
top, _, rest = d.partition("ROLLS")
check(f"roll 1: {s['failed']} frames could not be developed" in top and "the last photo with a fault was IMG_0006: not a Canon raw" in top,
      "its summary says how many had a fault, and why the last one had", top)
check("IMG_0002" in rest.partition("THE TIME BEFORE")[2], "and the log of the time before is in it", rest[-600:])

# ------------------------------------------ something writes over the program
c = started(1, 36)
at = symbols()["look_bits"] + 4000
r = go(c, f"poke {at:X} DEADBEEF\npress trash\nwait 600\npress trash\npress menu\nwait 500", "the program in memory is damaged")
check(r.ours == 0 and r.menu == 1 and r.buttons == 2, "it is not opened, and the buttons are Canon's again", (r.ours, r.menu, r.buttons))
r = go(c, OPEN + "at home", "and the next start")

c = started(1, 36)
go(c, shots(2), "two shots")
os.remove(c.path("FILMBACK/FILMS/" + HONEY))
r = go(c, OPEN + "press set\nwait 4000", "the roll's film is gone")
check(State(c).roll(1)["is_"] == 2 and c.names("DCIM/ROLL0001") == [], "it waits until the film is back")
c.put("FILMBACK/FILMS/" + HONEY, os.path.join(CARD, "FILMBACK/FILMS", HONEY))
go(c, OPEN + "press set\n" + wait_for_prints("ROLL0001", "FB_0002"), "and the film is back")

for what, data in {"empty": b"", "rubbish": os.urandom(3000), "a mistake": b"NAME X\nCURVE 1 2 1 3\n", "far too long": b"# x\n" * 9000,
                   "no name": b"SAT 100\n", "binary": bytes(range(256)) * 8}.items():
    c = started(1, 36)
    c.put("FILMBACK/FILMS/BAD.FLM", data)
    r = go(c, OPEN + "press right 0\npress set\nwait 200\npress wheel-down 15", f"a recipe that is {what}")
    check(r.ours == 1, f"a recipe that is {what} does no harm")
c = fresh_card()
shutil.rmtree(c.path("FILMBACK/FILMS"))
r = go(c, OPEN + "press set\nwait 200\npress set 3\npress wheel-down 3\npress up\nwait 300", "no films at all")
for i in range(60):
    c.put(f"FILMBACK/FILMS/F{i:02d}.FLM", b"NAME Film %d\nSAT %d\n" % (i, 50 + i))
r = go(c, OPEN + "press menu\nwait 200\npress set\nwait 200\npress wheel-up 3\nwait 200", "more films than fit")

for data in (b"", os.urandom(2012), b"FBST" + bytes(2008), open(c.path("AUTOEXEC.BIN"), "rb").read()):
    c = started(1, 36)
    for f in ("STATE1.DAT", "STATE2.DAT"):
        c.put("FILMBACK/" + f, data)
    r = go(c, OPEN, "both state files damaged")
    check(r.ours == 1, "both state files damaged: it starts afresh")
c = started(1, 36)
newest = max(("STATE1.DAT", "STATE2.DAT"), key=lambda f: int.from_bytes((c.read("FILMBACK/" + f) or bytes(12))[8:12], "little"))
d = bytearray(c.read("FILMBACK/" + newest)); d[300] ^= 4; c.put("FILMBACK/" + newest, bytes(d))
go(c, OPEN + CLOSE, "one state file damaged")
check(State(c).ok, "one state file damaged: the other one is used")

# ------------------------------------------------------------- a full card
c = started(1, 36)
go(c, shots(4), "four shots")
r = go(c, "free-kb 300\n" + OPEN + DEVELOP + "wait 9000", "the card is full")
check(r.ours == 1 and State(c).roll(1)["is_"] == 2, "a full card stops the developing, not the camera")
check(all(picture(c.read("DCIM/ROLL0001/" + x)) is not None for x in c.names("DCIM/ROLL0001")), "no half print is left on a full card", c.names("DCIM/ROLL0001"))
go(c, OPEN + DEVELOP + wait_for_prints("ROLL0001", "FB_0004"), "with room again")
check(len(c.names("DCIM/ROLL0001")) == 4, "with room again the rest follows")

# ------------------------------------------- every screen, every text on it
REPORT = "press trash\nwait 600\npress trash\nwait 1500\npress info\nwait 200\npress wheel-down\npress set\nwait 3000"


def fits(card, script, what, *options):
    """Filmback notes it when a text doesn't fit the screen."""
    go(card, script + "\n" + REPORT, what, *options)
    d = (card.read("FILMBACK/REPORT.TXT") or b"").decode("latin-1")
    off = [x for x in d.splitlines() if "runs off" in x]
    check("LOG" in d and not off, f"{what}: every text fits the screen", off)
    card.remove("FILMBACK/REPORT.TXT")


c = fresh_card()
fits(c, OPEN + "at welcome\npress set\nwait 200\nat shelf\n" + "press wheel-down\nwait 60\n" * 22 + "press set\nwait 1500\nat load_film\npress down\n"
     + "press right\nwait 60\n" * 5 + "press down\n" + "press right\nwait 60\n" * 12 + "press left 5\nat load_film\npress up 2\npress set\nwait 500\nat home",
     "the shelf and a new roll")
fits(c, shots(3) + "wait 500\n" + OPEN + "at home\npress right 2\npress set\nwait 200\nat rolls_list\npress set\nwait 200\npress down 3\nwait 100\n"
     "press menu\nwait 100\nat rolls_list\npress menu\nwait 200\nat home\npress right 1\npress set\nwait 100\nat setup\n"
     + "wait 60\npress set\nwait 60\npress set\nwait 60\npress set\nwait 60\npress set\nwait 60\npress wheel-down\n" * 14 + "wait 100\nat setup\npress set\nwait 100\nat help", "a loaded roll and the settings")
fits(c, OPEN + "press info\nwait 200\nat help\npress wheel-down 2\nwait 100\npress wheel-up 2\npress set\n" + "wait 60\npress wheel-down\n" * 6 + "wait 100\nat help",
     "the help", "--first-number", 4)
fits(c, OPEN + "press set\nwait 700\nat darkroom\npress set\nwait 200\npress wheel-down\n" + wait_for_prints("ROLL0001", "FB_0003") + "wait 1000\nat darkroom\n"
     "press set\nwait 200\nat home\npress right 2\npress set\nwait 100\nat rolls_list\npress set\nwait 100\npress down 2\npress set\nwait 100\npress down\nwait 100\n"
     "press up 2\nwait 100\npress set\nwait 300\nat prints\npress wheel-down 3\nwait 100\nat prints",
     "the darkroom, a developed roll and its prints", "--first-number", 4)
c = fresh_card()
go(c, OPEN + "press menu\nwait 200\nat home\n" + CLOSE + shots(1), "a raw before any film")
fits(c, OPEN + "wait 200\nat home\npress set\nwait 200\npress set\nwait 1300\nat load_film\npress up\nwait 100\npress right\nwait 100\npress set 2\nwait 300",
     "photos that are on no roll", "--first-number", 2)
c = started(1, 36)
c.put("DCIM/100EOS5D/IMG_0001.JPG", canon_jpeg)
fits(c, OPEN + "wait 300\nat home", "JPEG only", "--first-number", 2)
c = started(1, 36)
go(c, shots(3) + "wait 500", "three shots")
go(c, OPEN + DEVELOP + "until-file DCIM/ROLL0001/FB_0001.JPG 60000\nwait 300\noff", "switched off while developing", "--first-number", 4)
fits(c, OPEN + "wait 300\nat home", "after that, the first screen", "--first-number", 4)
check(State(c).settings[38] == 1, "it remembers that it was cut off")

# --------------------------------------------------------------- the tools
c = started(1, 36)
r = go(c, OPEN + "press info\nwait 200\npress wheel-down\npress set\nwait 5000", "a report")
d = (c.read("FILMBACK/REPORT.TXT") or b"").decode("latin-1")
check("SUMMARY" in d and "GOLD200" in d and "MHz" in d and "LOG" in d, "a report says how things are")
r = go(c, OPEN + "press info\nwait 200\npress wheel-down 2\npress set\nuntil-file FILMBACK/ROM1.BIN 60000\nwait 500", "a copy of the ROM")
check(len(c.read("FILMBACK/ROM1.BIN") or b"") == 8 << 20, "the ROM copy is 8 MB")
r = go(c, OPEN + "press info\nwait 200\npress set\nwait 200\npress wheel-down 7\npress menu\nwait 200\npress menu\nwait 200", "reading the help")

check.done()
