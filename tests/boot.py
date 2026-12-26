#!/usr/bin/env python3
"""boot.py - does Filmback start Canon's firmware exactly as it should?

boot-2012.txt is what Magic Lantern's 2012 build for the EOS 5D, the one that
people have used for years, does from its first instruction to the moment
Canon's first task ends: every register write and every call into Canon's
ROM, with its arguments, recorded in the virtual 5D. Filmback must do the
same, in the same order. The only differences allowed are addresses of its
own and of things on its stack.

Also checked: that it starts from wherever the camera puts it, and knows its
firmware even if some of the notes are wrong; which places in Canon's ROM the
programs know at all, and that each of them has been used on real 5Ds before
(proven.txt).

GPL-2.0-or-later. Part of Filmback.
"""
import glob
import hashlib
import hashlib
import os
import re
import struct
import subprocess

from rig import HERE, OUT, Card, Checks, run

check = Checks("boot")

# of its AUTOEXEC.BIN: from, to, sha256
PROVEN = (
    (0x0, 0x40, "073057132e85f24370143f7756cc80b94cbbbd9fcb27b9148c4cea497db1b93d", "the head"),
    (0x1000, 0x14C4, "c419da8c98c6684ff21dbde433a442d4c754973dedb15e8e6c05b5ca856fa881", "the start-up"),
    (0x1750, 0x1774, "66403f6a226d10c404e4894abff746a0c40c7366c859bb6a0728efea6ed0582f", "the task's beginning"),
    (0x35000, 0x350C0, "dd97e904b62c9625b77d44334bcb9700d7c9e11689ad98e52102b69a537341c5", "the part that moves it"),
)

want = [l.split() for l in open(os.path.join(HERE, "boot-2012.txt"))]
c = Card({"AUTOEXEC.BIN": os.path.join(OUT, "AUTOEXEC.BIN")})
trace = os.path.join(OUT, "boot.trace")
r = run(c, "wait 1000", "--quiet", "--boot-trace", trace)
got = [l.split() for l in open(trace)]
check(not r.crashed, "it starts", r.why)
check(len(got) == len(want), "the same number of steps", f"{len(got)} instead of {len(want)}")
OWN = range(0x980000, 0xA00000)
STACK = range(0x103F00, 0x104000)               # the first task's, in the virtual 5D
for i, (g, w) in enumerate(zip(got, want)):
    same = len(g) == len(w)
    for a, b in zip(g, w):
        if a == b:
            continue
        x = int(a, 16) if re.fullmatch(r"[0-9A-F]{8}", a) else 0
        y = int(b, 16) if re.fullmatch(r"[0-9A-F]{8}", b) else 0
        same = same and ((b.startswith("(") and x in OWN) or (x in STACK and y in STACK))
    check(same, f"step {i + 1}", f"{' '.join(g)} instead of {' '.join(w)}")

# ---- a real 5D starts Magic Lantern's 2012 build, and didn't start a rewrite
# of it that did the same steps. So the bytes themselves have to stay.
data = open(os.path.join(OUT, "AUTOEXEC.BIN"), "rb").read()
check(len(data) == 221184, "the file is as long as Magic Lantern's", len(data))
for a, b, sha, what in PROVEN:
    check(hashlib.sha256(data[a:b]).hexdigest() == sha, f"{what}: byte for byte what a real 5D has started")
check(not any(data[0x40:0x1000]) and not any(data[0x350C0:]), "nothing else around it")
for ms in (1500,):
    r = run(c, f"wait {ms}\npress menu\nwait 300", "--quiet")
    check(not r.crashed and r.canon == 0 and r.menu == 1, "and the camera works", r.why)

# ---- which places in Canon's ROM do the programs know?
src = os.path.join(HERE, "..", "boot")
known = {int(a, 16): n for n, a in re.findall(r"^\s+AT\s+(\w+),\s*0x([0-9A-F]+)", open(os.path.join(src, "canon.S")).read(), re.M)}
start = open(os.path.join(src, "start.S")).read()
known.update({int(a, 16): "start-up" for a in re.findall(r"0x(FF[0-9A-F]{6})", start)})
proven = {}
for line in open(os.path.join(HERE, "proven.txt")):
    if line.strip() and not line.startswith("#"):
        a, who, what = line.split(None, 2)
        proven[int(a, 16)] = (who, what.strip())
for a, n in known.items():
    if n not in ("start-up",):
        check(proven.get(a, ("",))[0] in ("2012", "soup"), f"{n} has been called on a real 5D before", f"{a:08X}")
# what must never be in there: writing the start-up switch, and changing it
# through Canon's firmware
FORBIDDEN = {0xFFFF89F0: "write_bootflag", 0xFFFF8AE0: "read_bootflag", 0xFFFF4074: "write_card_bootflag",
             0xFF8B7E18: "EnableBootDisk", 0xFF8B7E30: "DisableBootDisk"}
# the engine (fb_...) and view.c call nothing of Canon's, and pictures of letters can look like anything
DATA = re.compile(r"^fb_|^view_|look_|neutral|crc|marks")
# These run on stacks of Canon's, which may be at an odd word.
VISITORS = {"heard", "have_token", "switched_off", "gui_switch", "ui_dial", "post", "now"}
asked, visitors = set(), set()
for elf in ("starter.elf", "filmback.elf"):
    text = subprocess.run(["arm-none-eabi-objdump", "-d", os.path.join(OUT, elf)], capture_output=True, text=True, check=True).stdout
    name, words, seen = "", 0, set()
    for line in text.splitlines():
        m = re.match(r"^[0-9a-f]+ <(.+)>:", line)
        if m:
            name = m.group(1)
            continue
        m = re.match(r"^\s+[0-9a-f]+:\s+([0-9a-f]{8})\s+", line)
        if not m or DATA.search(name):
            continue
        if name in VISITORS:
            visitors.add(name)
            check(not re.search(r"\t(ldrd|strd)", line), f"{name} gets by with an odd stack")
        w = int(m.group(1), 16)
        words += 1
        if w in FORBIDDEN:
            check(False, f"{elf} knows {FORBIDDEN[w]}", name)
        # code words can look like anything; only constants are of interest
        if ".word" in line and re.match(r"8000|8001|8002|8003|8004|8005|0201|0204|0205", f"{w:08X}"):
            who, what = proven.get(w, ("nobody", ""))
            check(who != "nobody", f"{elf}: {name} uses property {w:08X}, which is on the list")
            if who == "asked":
                asked.add(name)
        if ".word" in line and 0xFF800000 <= w < 0xFFFE0000:
            seen.add(w)
            if proven.get(w, ("",))[0] == "asked":
                asked.add((name, w))
                known.setdefault(w, proven[w][1])
            check(w in known, f"{elf}: 0x{w:08X} in {name} is a known place")
    data = open(os.path.join(OUT, elf), "rb").read()
    for bad, what in FORBIDDEN.items():
        check(struct.pack("<I", bad) not in data, f"{elf} does not contain the address of {what}")
    check(words > 500 and len(seen) > 20, f"{elf} was really looked at", f"{words} words, {len(seen)} places")
# The starter that took whole rolls on a real 5D (0.2.1). 0.3.0 had another
# one, 0.3 seconds quicker, and photos were lost with it.
starter = b"".join(open(os.path.join(HERE, "..", "boot", f), "rb").read() for f in ("start.S", "starter.c", "starter.h", "starter.ld", "canon.S"))
check(hashlib.sha1(starter).hexdigest() == "08369f8aaf8d934074f786368e7813788dce3eab", "the starter is the one that is proven on a real 5D")
check(visitors == VISITORS, "everything that runs on Canon's stacks was looked at", VISITORS - visitors)
# Canon's photo layer: nobody has used it like this. It has to have been
# switched on, and only layer.c touches it.
check(asked and {n for n, _ in asked} <= {"layer_show", "layer_back"} and {w for _, w in asked} == {0xFFB0D9FC, 0xFFB0E070}, "only the photo layer is new to a 5D, in one place", asked)
app = {os.path.basename(f): open(f).read() for f in glob.glob(os.path.join(HERE, "..", "app", "**", "*.c"), recursive=True)}
check("return st.set.layer && !refused;" in app["layer.c"] and "big.full = layer_wanted() && layer_memory();" in app["lab.c"]
      and sum(t.count("layer_memory(") for t in app.values()) == 2 and "if (!ours ||" in app["layer.c"].split("int layer_show(void)")[1][:80],
      "and only when somebody has switched it on")
lab = open(os.path.join(HERE, "..", "app", "lab.c")).read()
check("v = yes ? 2 : 1;" in lab and "(yes && !st.set.awake)" in lab and "prop_request_change(PROP_AUTO_OFF, &v, 4);" in lab
      and sum(open(f).read().count("prop_request_change(") for f in glob.glob(os.path.join(HERE, "..", "app", "**", "*.c"), recursive=True)) == 1,
      "the camera is only told to stay awake, and only where that was switched on")
check.done()
