#!/usr/bin/env python3
"""
sheet.py - the contact sheet: leaving frames out, lighter, darker, and what
becomes of that; and the date on the print.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

import photos
from rig import CARD, OPEN, OUT, Checks, State, fresh_card, hashes, key, load_film, picture, run, setting, shots, small

check = Checks("sheet")
photos.make()
SHEET, DATE = 50, 51
READY = "wait 4500\nat contact\n"


def go(card, script, what, *options):
    before = hashes(card)
    r = run(card, "wait 2500\n" + script + "\nwait 300", "--quiet", *options)
    after = hashes(card)
    check(not r.crashed, f"{what}: nothing breaks", r.why)
    check(r.nvram == 0 and r.flash == 0 and r.unknown == 0, f"{what}: nothing kept in the camera changed, only known functions")
    check(all(after.get(k) == v for k, v in before.items()), f"{what}: the raws are untouched")
    check(len(r.at) == script.count("\nat ") and all(a == b for a, b in r.at), f"{what}: every step leads where it should", r.at)
    log = "".join((card.read("FILMBACK/" + n) or b"").decode("latin-1") for n in ("LOG1.TXT", "LOG2.TXT"))
    check("runs off" not in log, f"{what}: every text fits", [x for x in log.splitlines() if "runs off" in x])
    return r


def on_pc(i, film, *options):
    with tempfile.NamedTemporaryFile(suffix=".jpg") as out:
        subprocess.run([os.path.join(OUT, "fbdev"), os.path.join(CARD, "FILMBACK/FILMS", film), small(i), out.name, "--seed", str(key(100, i + 1)), *map(str, options)],
                       check=True, capture_output=True)
        return picture(open(out.name, "rb").read())


NAME = {2: "FB2_"}                      # where a roll 2 is looked at, it has the same photos on another film


def same(card, i, *options, film="GOLD200.FLM", roll=1):
    a, b = picture(card.read(f"DCIM/ROLL{roll:04d}/{NAME.get(roll, 'FB_')}{i + 1:04d}.JPG") or b""), on_pc(i, film, *options)
    return a is not None and a.shape == b.shape and (a == b).all()


def started(n, length=36, film=1):
    c = fresh_card()
    go(c, load_film(film, length, True), "loading a film")
    setting(c, SHEET, 1)
    go(c, shots(n) + "wait 900", "shooting")
    return c


def printed(roll, last, ms=60000):
    return f"until-file DCIM/ROLL{roll:04d}/{NAME.get(roll, 'FB_')}{last:04d}.JPG {ms}\nwait 1500\n"


def straight_on():
    # who only wants to go on presses SET once more
    c = started(3)
    r = go(c, OPEN + "press set\n" + READY + "press set\nwait 300\nat darkroom\npress set\n" + printed(1, 3), "straight on", "--first-number", 4)
    check(len(c.names("DCIM/ROLL0001")) == 3 and all(same(c, i) for i in range(3)), "straight on: the same prints as without it", c.names("DCIM/ROLL0001"))
    check(r.heap == 0, "the memory is given back", r.heap)
    check(c.read("FILMBACK/MARKS.DAT") is None, "nothing marked, nothing written")


def marking():
    # 2 left out, 3 lighter by two thirds, 4 darker by one, 5 marked and put
    # back: partly on the sheet, partly on the large picture, where the dial
    # goes from one to the next
    c = started(6)
    EDIT = ("press wheel-down 2\npress set\npress set\nwait 100\npress right\npress up 2\nwait 900\npress menu\nwait 100\nat contact\npress wheel-down\npress down\n"
            "press right\npress set\nwait 700\npress set\nwait 100\npress set\npress up\npress down\npress menu\n")
    r = go(c, OPEN + "press set\n" + READY + EDIT + "wait 900\npress wheel-down 2\npress set\nwait 300\nat darkroom\npress set\n" + printed(1, 6), "marking", "--first-number", 7)
    check(c.names("DCIM/ROLL0001") == [f"FB_{i:04d}.JPG" for i in (1, 3, 4, 5, 6)], "the one left out has no print", c.names("DCIM/ROLL0001"))
    check(same(c, 0) and same(c, 2, "--ev", .66) and same(c, 3, "--ev", -.33) and same(c, 4) and same(c, 5), "lighter, darker, and the others as they were")
    s = State(c).roll(1)
    check(s["is_"] == 3 and s["prints"] == 5 and s["failed"] == 1 and s["done"] == key(100, 6), "the roll is done", s)
    # once more, on another film: the marks belong to the photos
    r = go(c, OPEN + "press right\npress set\nwait 200\npress set\nwait 200\npress down\npress set\nwait 700\nat shelf\npress wheel-up\nwait 900\npress set\nwait 900\n" + "press menu\nwait 500\n", "again on another film", "--first-number", 7)
    s = State(c).rolls[0]
    r = go(c, OPEN + "press set\n" + READY + "press set\nwait 300\nat darkroom\npress set\n" + printed(2, 6), "its prints", "--first-number", 7)
    check(len(c.names("DCIM/ROLL0002")) == 5 and same(c, 2, "--ev", .66, film=s["film"], roll=2), "the marks still count on another film", (s, c.names("DCIM/ROLL0002")))
    # and only while the contact sheet is on
    c2 = started(3)
    go(c2, OPEN + "press set\n" + READY + "press right\npress set\npress set\npress right\npress menu\nwait 200\nat contact\npress menu\nwait 300\nat home", "leaving it again", "--first-number", 4)
    check(c2.read("FILMBACK/MARKS.DAT") is not None and State(c2).roll(1)["is_"] == 1, "leaving it keeps the marks, and the roll stays in", State(c2).rolls)
    setting(c2, SHEET, 0)
    go(c2, OPEN + "press set\nwait 300\npress set\n" + printed(1, 3), "switched off again", "--first-number", 4)
    check(len(c2.names("DCIM/ROLL0001")) == 3, "switched off, nothing is left out", c2.names("DCIM/ROLL0001"))


def all_out():
    # everything left out
    c = started(2)
    go(c, OPEN + "press set\n" + READY + "press right\npress set 2\npress right\npress set\npress right\nwait 200\npress set\nwait 4500\nat darkroom\npress set\nwait 300\nat home", "all of them left out", "--first-number", 3)
    check(not c.names("DCIM/ROLL0001") and State(c).roll(1)["is_"] == 3, "all of them left out: no prints, and the roll is done", State(c).rolls)


def rolls():
    # more than one roll, more than a page, and back over the edge of one
    c = started(40, 12)
    r = go(c, OPEN + "press set\n" + READY + "press set\n" + READY + "press set\n" + READY + "press set\n" + READY + "press left\nwait 600\npress set 2\npress right\nwait 200\npress set\nwait 300\nat darkroom\npress set\n"
           + printed(4, 39, 200000), "four rolls", "--first-number", 41)
    check([len(c.names(f"DCIM/ROLL{n:04d}")) for n in (1, 2, 3, 4)] == [12, 12, 12, 3], "one sheet after the other", [len(c.names(f"DCIM/ROLL{n:04d}")) for n in (1, 2, 3, 4)])


def pages():
    c = started(30, 0)
    r = go(c, OPEN + "press set\n" + READY + "press left\nwait 1500\npress set 2\npress menu\npress right 26\nwait 1500\npress set 2\npress info\npress set\nwait 300\npress set\n" + printed(1, 29, 200000), "two pages", "--first-number", 31)
    check(c.names("DCIM/ROLL0001") == [f"FB_{i:04d}.JPG" for i in range(1, 30) if i != 25], "a mark on every page", c.names("DCIM/ROLL0001"))


def interrupted():
    # interrupted: a half-press, PLAY, the battery, in and out again quickly
    for what, s in (("half a press", "half-press 300"), ("PLAY", "press play"), ("trash", "press trash")):
        c = started(8)
        r = go(c, OPEN + "press set\nwait 700\npress right 2\npress set\nwait 200\npress set\nwait 100\n" + s + "\nwait 1500", what, "--first-number", 9)
        check(r.heap == 0, f"{what}: the memory is given back at once", r.heap)
        r = go(c, OPEN + "press set\n" + READY + "press set\nwait 300\npress set\n" + printed(1, 8), f"{what}, and again", "--first-number", 9)
        check(len(c.names("DCIM/ROLL0001")) >= 7, f"{what}: it goes on later", c.names("DCIM/ROLL0001"))


def quick():
    c = started(8)
    r = go(c, OPEN + "press set\npress menu\npress set\nwait 30\npress menu\nwait 10\npress set\nwait 400\npress menu\npress set\n" + READY + "press menu\nwait 400\nat home", "in and out", "--first-number", 9)
    check(r.heap == 0, "in and out: the memory is given back", r.heap)


def broken():
    # no film, no raw, damaged marks
    c = started(3)
    c.put("FILMBACK/MARKS.DAT", b"FBMK" + bytes(range(200)))
    c.put("DCIM/100EOS5D/IMG_0002.CR2", b"II*\0nothing")
    go(c, OPEN + "press set\n" + READY + "press set\nwait 300\npress set\n" + printed(1, 3), "a damaged raw and damaged marks", "--first-number", 4)
    check(len(c.names("DCIM/ROLL0001")) == 2, "a damaged raw doesn't stop it", c.names("DCIM/ROLL0001"))
    c = started(2)
    c.remove("FILMBACK/FILMS/GOLD200.FLM")
    go(c, OPEN + "press set\n" + READY + "press set\nwait 300\npress set\nwait 1500", "without the film", "--first-number", 3)


def dates():
    # ---- the date
    for kind in (1, 2, 3):
        c = started(1)
        setting(c, SHEET, 0)
        setting(c, DATE, kind)
        go(c, OPEN + "press set\n" + printed(1, 1), f"date {kind}", "--first-number", 2)
        check(same(c, 0, "--stamp", kind) and not same(c, 0), f"date {kind} is on the print, as from the computer")


with ThreadPoolExecutor(os.cpu_count()) as ex:
    for job in [ex.submit(f) for f in (straight_on, marking, all_out, rolls, pages, interrupted, quick, broken, dates)]:
        job.result()
check.done()
