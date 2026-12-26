#!/usr/bin/env python3
"""trouble.py - the battery pulled, the card refusing, and buttons at random.

    trouble.py [EVERY]      try every EVERY-th moment (default 4; 1 takes long)

Whatever happens, the next start must work, every print that is there must
be whole once the roll is done, and no raw may have changed.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import random
import sys
from concurrent.futures import ThreadPoolExecutor

import photos
from rig import DEVELOP, OPEN, Checks, State, fresh_card, hashes, load_film, picture, run, setting, shots, small

photos.make()
check = Checks("trouble")
EVERY = int(sys.argv[1]) if len(sys.argv) > 1 else 4
N = 3
WORK = "wait 2500\n" + OPEN + DEVELOP + "wait 7000\n"


def ready():
    c = fresh_card()
    run(c, "wait 2700\n" + load_film(1, 36, True), "--quiet")
    run(c, "wait 2500\n" + shots(N) + "wait 800", "--quiet")
    return c


def always(c, r, raws, what):
    out = [(not r.crashed, f"{what}: no crash", r.why), (r.nvram == 0 and r.flash == 0, f"{what}: the camera's memory is untouched", ""),
           (hashes(c) == raws, f"{what}: the raws are untouched", "")]
    return out


def finish(c, raws, what):
    """After the trouble: two starts, the roll developed, everything whole."""
    out = []
    for k in range(3):                  # a start that was cut off costs the next one Filmback
        r = run(c, WORK, "--quiet", "--first-number", N + 1)
        out += always(c, r, raws, f"{what}, start {k + 1}")
        s = State(c)
        one = s.roll(1) if s.ok else None
        if one and one["is_"] == 3:
            break
    names = [n for n in c.names("DCIM/ROLL0001") if n.endswith(".JPG")]
    whole = [n for n in names if picture(c.read("DCIM/ROLL0001/" + n)) is not None]
    out.append((one is not None and one["is_"] == 3 and len(whole) == N and names == whole, f"{what}: the whole roll is developed in the end",
                f"{one} {names} {whole}"))
    c.close()
    return out


base = ready()
r = run(base, WORK, "--quiet")
total = int(r.ops)
base.close()


def cut(job):
    n, partial = job
    c = ready()
    raws = hashes(c)
    r = run(c, f"cut-at {n}\n" + WORK, "--quiet", "--first-number", N + 1, *(["--cut-partial"] if partial else []))
    what = f"battery pulled at step {n} of {total}"
    return always(c, r, raws, what) + finish(c, raws, what)


def refuse(job):
    kind, n = job
    c = ready()
    raws = hashes(c)
    r = run(c, f"{kind} {n}\n" + WORK, "--quiet", "--first-number", N + 1)
    what = f"{kind} {n}"
    return always(c, r, raws, what) + finish(c, raws, what)


def monkey(seed):
    """Someone who presses everything, shoots, and switches off."""
    rng = random.Random(seed)
    c = ready()
    if seed % 3 == 0:                   # the start picture, when the camera starts
        setting(c, 45, 1)
    if seed % 2:                        # the contact sheet, and the date
        setting(c, 50, 1)
        setting(c, 51, seed % 4)
    layer = "--photo-layer", rng.randint(0, 3)
    if seed % 4 > 1:                    # large photos on Canon's layer, whatever it does
        setting(c, 53, 1)
    out = []
    buttons = ["set"] * 5 + ["wheel-up", "wheel-down"] * 3 + ["up", "down", "left", "right"] * 2 + ["menu", "trash", "trash", "play", "info", "jump", "print", "zoom-in"]
    number = N + 1
    for session in range(4):
        s = f"wait {rng.choice([300, 900, 2500, 2500, 2500])}\n"
        for _ in range(rng.randint(10, 90)):
            k = rng.random()
            if k < .06:
                s += f"shoot {small(rng.randint(0, 5))}\n"
                number += 1
            elif k < .12:
                s += f"wait {rng.randint(1, 4000)}\n"
            elif k < .15:
                s += f"half-press {rng.choice([50, 300, 1500])}\n"
            else:
                s += f"press {rng.choice(buttons)} {rng.choice([1, 1, 1, 2, 5])}\nwait {rng.choice([0, 0, 20, 100, 300])}\n"
        s += rng.choice(["off", "off 200", "battery", "wait 500"])
        shot_before = hashes(c)
        r = run(c, s, "--quiet", "--first-number", N + 1 if session == 0 else first, "--review", rng.choice([0, 0, 2]), "--seed", seed * 10 + session,
                "--menu-ms", rng.choice([20, 60, 60, 60, 150, 400]), "--photo-ms", rng.choice([1, 200, 200, 1500]), *layer)
        first = number
        out += [(not r.crashed, f"monkey {seed}.{session}: no crash", r.why), (r.nvram == 0 and r.flash == 0, f"monkey {seed}.{session}: memory", "")]
        now = hashes(c)
        out.append((all(now.get(k) == v for k, v in shot_before.items()), f"monkey {seed}.{session}: the raws are untouched", ""))
        out.append((r.unknown == 0, f"monkey {seed}.{session}: only known functions", ""))
    r = run(c, "wait 2500\nwait 6000\n" + OPEN, "--quiet", "--first-number", number, *layer)
    if r.ours != 1:                     # a start that was cut off costs the next one Filmback
        r = run(c, "wait 2500\n" + OPEN, "--quiet", "--first-number", number, *layer)
    out.append((r.ours == 1 and not r.crashed, f"monkey {seed}: Filmback still opens", r.why))
    c.close()
    return out


jobs = [(cut, (n, bool(n // EVERY % 2))) for n in range(1, total + 1, EVERY)]
jobs += [(refuse, (k, n)) for k in ("fail-write", "fail-open") for n in range(1, 60, max(EVERY // 2, 1))]
jobs += [(monkey, s) for s in range(1, 1 + 120 // EVERY)]
with ThreadPoolExecutor(os.cpu_count()) as ex:
    for results in ex.map(lambda j: j[0](j[1]), jobs):
        for ok, what, more in results:
            check(ok, what, more)
check.done()
