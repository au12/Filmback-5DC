#!/usr/bin/env python3
"""install.py - does prepare-card.sh mark a card's first sector, and only
the first sector of a real memory card?

GPL-2.0-or-later. Part of Filmback.
"""
import os
import struct
import subprocess
import tempfile

from rig import HERE, Checks

check = Checks("install")
SH = os.path.join(HERE, "..", "install", "prepare-card.sh")
T = tempfile.mkdtemp()


def sector(kind):
    s = bytearray(os.urandom(512))
    s[0:3] = b"\xeb\x3c\x90"
    s[3:11] = b"MSDOS5.0"
    struct.pack_into("<HBH", s, 11, 512, 64, 1)
    if kind == "FAT16":
        s[43:54], s[54:62] = b"NO NAME    ", b"FAT16   "
    elif kind == "FAT32":
        s[71:82], s[82:90] = b"NO NAME    ", b"FAT32   "
    s[510:512] = b"\x55\xaa"
    return bytes(s)


def mark(data, shell):
    old, new = os.path.join(T, "old"), os.path.join(T, "new")
    open(old, "wb").write(data)
    if os.path.exists(new):
        os.remove(new)
    r = subprocess.run([shell, SH, "--sector", old, new], capture_output=True, text=True)
    return r.returncode, open(new, "rb").read() if os.path.exists(new) else None, r.stderr


for shell in ("sh", "bash"):
    for kind, label, boot in (("FAT16", 43, 64), ("FAT32", 71, 92)):
        s = sector(kind)
        code, out, err = mark(s, shell)
        want = bytearray(s)
        want[label:label + 11] = b"EOS_DEVELOP"
        want[boot:boot + 8] = b"BOOTDISK"
        check(code == 0 and out == bytes(want), f"{shell}: {kind}: the two words are in place, nothing else changed", err)
        code, again, err = mark(out, shell)
        check(code == 0 and again == out, f"{shell}: {kind}: doing it twice changes nothing more", err)
    s = sector("FAT16")
    big = bytearray(s); struct.pack_into("<H", big, 11, 4096)
    for what, bad in {"no signature": s[:510] + b"\0\0", "not FAT": sector("other").replace(b"FAT", b"XXX"), "4K sectors": bytes(big),
                      "half a sector": s[:300], "nothing": b""}.items():
        code, out, err = mark(bad, shell)
        check(code != 0 and "Stopped" in err, f"{shell}: {what}: refused")
r = subprocess.run(["sh", SH, "/nowhere"], capture_output=True, text=True)
check(r.returncode != 0, "a card that isn't there is refused")
check.done()
