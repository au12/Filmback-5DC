#!/usr/bin/env python3
"""
full.py - a roll is full: the light, and the screen that comes up by itself.

Taking pictures comes first in all of this: a photo that is being looked at, a
finger on the shutter button, a camera that is falling asleep.

GPL-2.0-or-later. Part of Filmback.
"""
import re
import sys

from rig import CLOSE, OPEN, Checks, State, fresh_card, load_film, run, setting, shots

check = Checks("full")
FULL, SEEN = 7, 48                      # settings: what happens; which roll has been told of


def go(card, script, what, *options):
    r = run(card, script, "--quiet", *options)
    check(not r.crashed, f"{what}: nothing breaks", r.why)
    check("runs off" not in "".join((card.read("FILMBACK/" + n) or b"").decode("latin-1") for n in ("LOG1.TXT", "LOG2.TXT")), f"{what}: every text fits")
    check(r.nvram == 0 and r.flash == 0 and r.unknown == 0, f"{what}: nothing kept in the camera changed, only known functions")
    check(len(r.at) == script.count("\nat ") and all(a == b for a, b in r.at), f"{what}: every step leads where it should", r.at)
    r.shows = {n: dict(zip(("display", "menu", "play", "ours", "buttons"), map(int, v))) for n, *v in
               re.findall(r"^SHOW (.+?) display=(\d) menu=(\d) play=(\d) ours=(\d) buttons=(\d+)", r.text, re.M)}
    return r


def full_card(length=12):
    c = fresh_card()
    go(c, "wait 2500\n" + load_film(1, length, True), "loading a film")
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
for value, screen in ((1, 0), (2, 0), (0, 1)):
    c = full_card()
    setting(c, FULL, value)
    r = go(c, "wait 2500\n" + shots(12) + "wait 12000\nshow then", f"set to {value}")
    check(r.shows["then"]["ours"] == screen, f"set to {value}: the screen {'comes' if screen else 'stays dark'}", r.shows)

# Canon doesn't open its menu
c = full_card()
r = go(c, "wait 2500\n" + shots(12) + "wait 40000\nshow then", "the screen doesn't come", "--menu-ms", 60000)
r = go(c, "wait 2500\n" + shots(12) + "wait 8000\npress play\nwait 3000\nshow play", "PLAY is quicker", "--first-number", 13)
check.done()
