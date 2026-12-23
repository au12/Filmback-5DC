#!/usr/bin/env python3
"""starter.py - does the starter always end up with a working camera?

Runs AUTOEXEC.BIN in the virtual 5D with stand-in main programs that work,
crash or hang, with damaged files, and with the battery pulled at every
possible moment.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import struct
import sys

from rig import OUT, Card, Checks, run

A = os.path.join(OUT, "AUTOEXEC.BIN")
stub = lambda n: os.path.join(OUT, n + ".BIN")
check = Checks("starter")
MAIN, PREV, GUARD, SAID = "FILMBACK/FILMBACK.BIN", "FILMBACK/PREVIOUS.BIN", "FILMBACK/START.DAT", "STUB.TXT"
LONG = "wait 14000\npress menu\nwait 300"


def start(card, script="wait 3000\npress menu\nwait 300", *options):
    card.remove(SAID)
    r = run(card, script, "--quiet", *options)
    return r, (card.read(SAID) or b"").decode()


def works(r, what):
    check(not r.crashed and r.menu == 1, f"{what}: the camera's own menu opens", r.why)
    check(r.flash == 0 and r.nvram == 0, f"{what}: nothing kept in the camera was changed")


def guard(card):
    d = card.read(GUARD)
    return struct.unpack("<IIII", d)[1:3] if d and len(d) == 16 else (0, 0)


# a good one
c = Card({"AUTOEXEC.BIN": A, MAIN: stub("good1")})
r, said = start(c)
works(r, "a good version")
check(said == "good 1 started\n", "a good version starts", repr(said))
check(c.read(GUARD) is None, "a good start leaves no mark behind")

# replaced by one that crashes
c.put(PREV, stub("good1"))
for bad in ("crash1", "hang1", "never1"):
    c.put(MAIN, stub(bad))
    r, said = start(c, LONG)
    check(said == f"{bad[:-1]} 1 started\n", f"{bad}: was tried", repr(said))
    check(guard(c)[0] != 0, f"{bad}: the failed start is on record")
    r, said = start(c)
    works(r, f"{bad}: the start after")
    check(said == "", f"{bad}: the start after is plain Canon", repr(said))
    check(guard(c)[1] != 0 and guard(c)[0] == 0, f"{bad}: which version failed is on record")
    for n in range(2):
        r, said = start(c)
        works(r, f"{bad}: later start {n}")
        check(said == "good 1 started\n", f"{bad}: later start {n} runs the previous version", repr(said))
    c.put(MAIN, stub("good2"))
    r, said = start(c)
    works(r, f"{bad}: after a fix")
    check(said == "good 2 started\n", f"{bad}: a new version is tried at once", repr(said))

# one that crashes, and nothing to go back to
c = Card({"AUTOEXEC.BIN": A, MAIN: stub("crash1")})
start(c, LONG)
r, said = start(c)
works(r, "no previous version")
check(said == "", "no previous version: plain Canon", repr(said))
c.close()

# damaged files
good = open(stub("good1"), "rb").read()
flipped = bytearray(good)
flipped[200] ^= 1
for what, data in {"a flipped bit": bytes(flipped), "a file cut short": good[:200], "an empty file": b"",
                   "rubbish": bytes(range(256)) * 40, "a file too long": good + b"\0" * 4,
                   "a wrong address": good[:4] + struct.pack("<I", 0x100000) + good[8:],
                   "far too big": good + b"\0" * 600000}.items():
    c = Card({"AUTOEXEC.BIN": A, MAIN: data})
    r, said = start(c)
    works(r, what)
    check(said == "", f"{what}: is not run", repr(said))
    c.put(PREV, stub("good2"))
    r, said = start(c)
    works(r, f"{what}, with a previous version")
    check(said == "good 2 started\n", f"{what}: the previous version runs", repr(said))
    c.close()

# nothing there at all
c = Card({"AUTOEXEC.BIN": A})
r, said = start(c, "wait 9000\npress menu\nwait 300")
works(r, "no main program")
c.close()

# the trash button, and switching off early
c = Card({"AUTOEXEC.BIN": A, MAIN: stub("good1")})
r, said = start(c, "wait 400\npress trash 4\nwait 3000\npress menu\nwait 300")
works(r, "trash held")
check(said == "", "trash held: plain Canon", repr(said))
c.put(MAIN, stub("slow1"))
for ms in range(0, 3400, 200):
    r, said = start(c, f"wait {ms}\noff 400")
    check(not r.crashed, f"off after {ms} ms: no crash", r.why)
    r, said = start(c, "wait 4000\npress menu\nwait 300")
    works(r, f"off after {ms} ms, then on")
    check(said == "slow 1 started\n", f"off after {ms} ms: doesn't count as a failed start", repr(said))
c.close()

# another firmware version
c = Card({"AUTOEXEC.BIN": A, MAIN: stub("good1")})
r, said = start(c, "wait 3000", "--other-firmware")
check(r.canon == 1 and not r.crashed and r.ops == 0, "other firmware: Canon's own start-up runs, nothing else", r.why)
c.close()

# the card refuses to be written: no way to notice a crash, so don't start
for script in ("fail-open 1\n", "free-kb 0\n"):
    c = Card({"AUTOEXEC.BIN": A, MAIN: stub("good1")})
    r, said = start(c, script + "wait 3000\npress menu\nwait 300")
    works(r, "a card that can't be written")
    c.close()

# the battery pulled at every single card operation
c = Card({"AUTOEXEC.BIN": A, MAIN: stub("good1"), PREV: stub("good2")})
r, said = start(c)
last = int(r.ops)
for partial in ([], ["--cut-partial"]):
    for n in range(1, last + 1):
        c = Card({"AUTOEXEC.BIN": A, MAIN: stub("good1"), PREV: stub("good2")})
        r, said = start(c, f"cut-at {n}\nwait 3000", *partial)
        check(not r.crashed, f"battery pulled at step {n}: no crash", r.why)
        ran = []
        for k in range(3):
            r, said = start(c)
            works(r, f"battery pulled at step {n}, start {k + 1}")
            ran.append(said)
        check(any(x.startswith("good") for x in ran), f"battery pulled at step {n}: Filmback comes back", repr(ran))
        c.close()

check.done()
