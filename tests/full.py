#!/usr/bin/env python3
"""
full.py - a roll is full: the light, the screen that comes up by itself, and
the roll that develops when nobody says no.

Taking pictures comes first in all of this: a photo that is being looked at, a
finger on the shutter button, a camera that is falling asleep.

GPL-2.0-or-later. Part of Filmback.
"""
import re
import sys

from rig import CLOSE, OPEN, Checks, State, fresh_card, hashes, load_film, run, setting, shots

check = Checks("full")
FULL, AWAKE, AT_WORK, SEEN, SHEET, CUT = 7, 37, 38, 48, 50, 52     # settings: what happens; which roll has been told of; ...
DEVELOPS, NOTHING, LIGHT, SCREEN = range(4)


def go(card, script, what, *options):
    r = run(card, script, "--quiet", *options)
    check(not r.crashed, f"{what}: nothing breaks", r.why)
    check("runs off" not in "".join((card.read("FILMBACK/" + n) or b"").decode("latin-1") for n in ("LOG1.TXT", "LOG2.TXT")), f"{what}: every text fits")
    check(r.nvram == 0 and r.flash == 0 and r.unknown == 0, f"{what}: nothing kept in the camera changed, only known functions")
    check(len(r.at) == script.count("\nat ") and all(a == b for a, b in r.at), f"{what}: every step leads where it should", r.at)
    r.shows = {n: dict(zip(("display", "menu", "play", "ours", "buttons"), map(int, v))) for n, *v in
               re.findall(r"^SHOW (.+?) display=(\d) menu=(\d) play=(\d) ours=(\d) buttons=(\d+)", r.text, re.M)}
    return r


def full_card(length=12, does=SCREEN):
    c = fresh_card()
    go(c, "wait 2500\n" + load_film(1, length, True), "loading a film")
    setting(c, FULL, does)
    return c


LOOK = "wait 10500\nshow up\nat full\nwait 9000\nshow still\n"
for review in (0, 2, 4):
    c = full_card()
    r = go(c, "wait 2500\n" + shots(11) + "wait 6000\nshow early\n" + shots(1) + f"wait {review * 1000 + 800}\n" + LOOK + "press wheel-down\nwait 700\nshow gone\nwait 6000\nshow later",
           f"looked at for {review} s", "--review", review)
    s = r.shows
    check(s["early"]["display"] == 0, "nothing happens after the last but one", s)
    check(s["up"]["ours"] == s["still"]["ours"] == 1, f"looked at for {review} s: the screen comes up and stays", s)
    check(s["gone"]["display"] == 0 and s["later"]["display"] == 0 and r.buttons == 0, "any button sends it away, for good", s)
    r = go(c, "wait 2500\n" + OPEN + "at home\nwait 200", "opening later", "--first-number", 13)

c = full_card()
r = go(c, "wait 2500\n" + shots(12) + LOOK + "press set\nwait 300\nat darkroom", "SET")
r = go(c, "wait 2500\nwait 8000\nshow dark\n" + OPEN + "at home", "the next start", "--first-number", 13)
check(r.shows["dark"]["display"] == 0, "it is told once")

# it goes on: the next roll is in. The screen waits for a pause
c = full_card()
r = go(c, "wait 2500\n" + "".join(shots(1) + "wait 700\n" for _ in range(16)) + "wait 4000\nshow busy\nwait 9000\nshow after", "shooting on")
check(r.shows["busy"]["ours"] == 0, "nothing gets in the way of more photos", r.shows)
check([x["frames"] for x in State(c).rolls[:2]] in ([4, 12], [16, 0]) or sum(x["frames"] for x in State(c).rolls) <= 16, "the rolls are right", State(c).rolls[:2])

# a finger on the shutter button
c = full_card()
r = go(c, "wait 2500\n" + shots(12) + "half-press 14000\nwait 13000\nshow half\nwait 6000\nshow then", "half a press")
check(r.shows["half"]["display"] == 0, "not while the shutter button is half down", r.shows)
c = full_card()
r = go(c, "wait 2500\n" + shots(12) + LOOK + "half-press 500\nwait 900\nshow gone\nwait 5000\nshow later", "half a press while it shows")
check(r.shows["gone"]["display"] == r.shows["later"]["display"] == 0, "a half-press takes it away, and it doesn't come back", r.shows)
r = go(c, "wait 2500\n" + OPEN + "at full\npress down\nwait 600\n" + OPEN + "at home", "but nobody has answered it: it is there when Filmback opens", "--first-number", 13)

# the settings
for value, screen in ((NOTHING, 0), (LIGHT, 0), (SCREEN, 1), (DEVELOPS, 1)):
    c = full_card(12, value)
    r = go(c, "wait 2500\n" + shots(12) + "wait 12000\nshow then", f"set to {value}")
    check(r.shows["then"]["ours"] == screen, f"set to {value}: the screen {'comes' if screen else 'stays dark'}", r.shows)

# Canon doesn't open its menu
c = full_card()
r = go(c, "wait 2500\n" + shots(12) + "wait 40000\nshow then", "the screen doesn't come", "--menu-ms", 60000)
r = go(c, "wait 2500\n" + shots(12) + "wait 8000\npress play\nwait 3000\nshow play", "PLAY is quicker", "--first-number", 13)

# ---- nobody says no: it develops
UP = "wait 10500\nat full\n"             # the countdown has some 18 seconds to go
c = full_card(12, DEVELOPS)
before = None
r = go(c, "wait 2500\n" + shots(12) + UP + "wait 12000\nat full\nwait 9000\nat darkroom\nuntil-file DCIM/ROLL0001/IMG_0012.JPG 60000\nwait 2000\nat darkroom\nshow done", "put down")
s = State(c)
check(s.roll(1)["is_"] == 3 and s.roll(1)["prints"] == 12 and len(c.names("DCIM/ROLL0001")) == 12, "put down, the whole roll develops by itself", s.rolls[:2])
check(s.settings[SEEN] == 1 and s.settings[AT_WORK] == 0, "and that is that", s.settings[36:53])
r = go(c, "wait 2500\nwait 40000\nshow dark", "the start after that", "--first-number", 13)
check(r.shows["dark"]["display"] == 0 and len(c.names("DCIM")) == 2, "it doesn't come back", c.names("DCIM"))

for press, what in (("press wheel-down", "a dial"), ("press trash", "the trash button"), ("half-press 500", "half a press"), ("press play", "PLAY")):
    c = full_card(12, DEVELOPS)
    r = go(c, "wait 2500\n" + shots(12) + UP + press + "\nwait 40000\nshow then", what)
    check(not c.names("DCIM/ROLL0001") and State(c).roll(1)["is_"] != 3, f"{what} is a no", c.names("DCIM"))
c = full_card(12, DEVELOPS)
r = go(c, "wait 2500\n" + shots(12) + UP + "press set\nwait 300\nat darkroom\nwait 9000", "SET is a yes, at once")
check(len(c.names("DCIM/ROLL0001")) > 1, "SET is a yes, at once", c.names("DCIM/ROLL0001"))
c = full_card(12, DEVELOPS)
r = go(c, "wait 2500\n" + shots(12) + UP + "wait 15000\n" + shots(3) + "wait 9000", "a photo in the last moment")
check(len([x for x in c.names("DCIM/100EOS5D") if x.endswith("CR2")]) == 15, "a photo in the last moment is taken", c.names("DCIM/100EOS5D"))

# who opens Filmback is there, and gets no countdown
c = full_card(12, SCREEN)
go(c, "wait 2500\n" + shots(12) + "wait 900", "a full roll")
setting(c, FULL, DEVELOPS)
r = go(c, "wait 2500\n" + OPEN + "at full\nwait 30000\nat full", "opened by hand", "--first-number", 13)
check(not c.names("DCIM/ROLL0001"), "opened by hand, it waits for an answer")

# with the contact sheet somebody has to look first; and a camera that fell
# asleep over it twice doesn't try again, unless it may stay awake
for byte, more, developed, what in ((SHEET, 0, 0, "with the contact sheet"), (CUT, 0, 0, "cut off twice"), (CUT, 1, 1, "cut off twice, but awake now")):
    c = full_card(12, DEVELOPS)
    setting(c, byte, 2 if byte == CUT else 1)
    setting(c, AWAKE, more)
    r = go(c, "wait 2500\n" + shots(12) + UP + "wait 30000", what)
    check(bool(c.names("DCIM/ROLL0001")) == bool(developed), f"{what}: {'it develops' if developed else 'it waits'}", c.names("DCIM"))
c = full_card(12, DEVELOPS)
r = go(c, "wait 2500\n" + shots(12) + UP + "wait 22000\nbattery", "the battery out in the middle")
n = len(c.names("DCIM/ROLL0001"))
check(State(c).settings[AT_WORK] == 1 and 0 < n < 12, "the battery out in the middle", n)
r = go(c, "wait 2500\n" + OPEN + "press set\nwait 300\npress set\nuntil-file DCIM/ROLL0001/IMG_0012.JPG 60000\nwait 2000", "and on", "--first-number", 13)
check(State(c).roll(1)["is_"] == 3 and State(c).settings[CUT] == 0, "it goes on, and is forgiven", State(c).settings[36:53])
check.done()
