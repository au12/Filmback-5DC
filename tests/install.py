#!/usr/bin/env python3
"""install.py - does prepare-card.sh mark a card's first sector, and only
the first sector of a real memory card? And does the whole script do what it
says, on a make-believe Mac and a make-believe Linux?

GPL-2.0-or-later. Part of Filmback.
"""
import os
import shutil
import struct
import subprocess
import tempfile

from rig import CARD, HERE, Checks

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

# ---- the whole script. The commands that would touch a real disk are
# stand-ins; the card's folder and its raw device are a folder and a file.
STANDINS = {
    "uname": 'echo "$SYSTEM"',
    "sudo": 'echo "sudo $*" >> "$LOG"; exec "$@"',
    "sync": "",
    "umount": 'echo "umount $*" >> "$LOG"',
    "df": """if [ "$1" = -PT ]; then t="vfat "; else t=; fi
echo "Filesystem Type 512-blocks Used Available Capacity Mounted on"; echo "$DEVICE ${t}1000 10 990 1% $WHERE" """,
    "diskutil": """echo "diskutil $*" >> "$LOG"
[ "$1" = info ] && printf '   File System Personality:   %s\\n   Device Location:           %s\\n   Removable Media:           %s\\n' "$FS" "$PLACE" "$MEDIA"
[ "$BUSY" = 1 ] && [ "$1" = unmount ] && exit 1
exit 0""",
}


def whole(system, kind="FAT32", photo=b"a photo", arg=None, ran=False, films={}, fs="MS-DOS FAT32", place="External", media="Removable", busy="0", spoil=None, shell="sh"):
    d = tempfile.mkdtemp()
    for n, body in STANDINS.items():
        os.makedirs(d + "/bin", exist_ok=True)
        open(f"{d}/bin/{n}", "w").write("#!/bin/sh\n" + body + "\n")
        os.chmod(f"{d}/bin/{n}", 0o755)
    volume = d + "/Volumes/EOS DIGITAL"
    os.makedirs(volume + "/DCIM/100EOS5D")
    open(volume + "/DCIM/100EOS5D/IMG_0001.CR2", "wb").write(photo)
    if ran:
        os.makedirs(volume + "/FILMBACK")
        open(volume + "/FILMBACK/STATE2.DAT", "wb").write(b"notes")
    for n, text in films.items():
        os.makedirs(volume + "/FILMBACK/FILMS", exist_ok=True)
        open(f"{volume}/FILMBACK/FILMS/{n}", "wb").write(text)
    os.makedirs(d + "/dev")
    raw = d + ("/dev/rdisk4s1" if system == "Darwin" else "/dev/disk4s1")
    disk = sector(kind) + os.urandom(65536)
    open(raw, "wb").write(disk)
    kit = d + "/kit"
    os.makedirs(kit)
    shutil.copy(SH, kit)
    shutil.copy(os.path.join(HERE, "..", "films", "SHIPPED.TXT"), kit + "/films-known.txt")
    shutil.copytree(CARD, kit + "/card")
    if spoil:
        spoil(d)
    env = {**os.environ, "PATH": d + "/bin:" + os.environ["PATH"], "SYSTEM": system, "LOG": d + "/log", "DEVICE": d + "/dev/disk4s1",
           "WHERE": volume, "FS": fs, "PLACE": place, "MEDIA": media, "BUSY": busy}
    r = subprocess.run([shell, kit + "/prepare-card.sh", arg or volume + "/"], capture_output=True, text=True, env=env)
    log = open(d + "/log").read() if os.path.exists(d + "/log") else ""
    return r, volume, disk, open(raw, "rb").read(), log


for system in ("Darwin", "Linux"):
    for kind in ("FAT32", "FAT16"):
        r, volume, before, after, log = whole(system, kind)
        what = f"{system}, {kind}"
        check(r.returncode == 0 and "The card is ready" in r.stdout, f"{what}: it says it is done", r.stdout + r.stderr)
        check("start-up switch" in r.stdout and "step 2" in r.stdout, f"{what}: and what the camera still needs", r.stdout)
        same = [n for n in range(len(before)) if before[n] != after[n]]
        check(len(before) == len(after) and 0 < len(same) <= 19 and max(same) < 100, f"{what}: at most 19 bytes of the disk are different", same)
        check(b"EOS_DEVELOP" in after[:100] and b"BOOTDISK" in after[:110], f"{what}: the card is marked")
        for root, _, files in os.walk(CARD):
            for f in files:
                p = os.path.relpath(os.path.join(root, f), CARD)
                check(os.path.exists(volume + "/" + p) and open(volume + "/" + p, "rb").read() == open(os.path.join(root, f), "rb").read(), f"{what}: {p} is on the card")
        check(open(volume + "/DCIM/100EOS5D/IMG_0001.CR2", "rb").read() == b"a photo", f"{what}: the photos are still there")
        check(("diskutil eject" in log) == (system == "Darwin"), f"{what}: it is ejected", log)
# the films of 0.2: gone if they are as they came, kept if somebody made them their own
OLD = open(os.path.join(HERE, "old-honey200.flm"), "rb").read()
for system in ("Darwin", "Linux"):
    volume = whole(system, films={"HONEY200.FLM": OLD, "MINE.FLM": b"NAME Mine\n"})[1] + "/FILMBACK/FILMS/"
    check(not os.path.exists(volume + "HONEY200.FLM") and os.path.exists(volume + "MINE.FLM"), f"{system}: an old film goes, one's own stays")
    volume = whole(system, films={"HONEY200.FLM": OLD + b"GRAIN 40\n"})[1] + "/FILMBACK/FILMS/"
    check(os.path.exists(volume + "HONEY200.FLM"), f"{system}: an old film that was changed stays")
    # a film that still comes with Filmback: an old version is replaced, one that somebody changed stays
    now = open(os.path.join(CARD, "FILMBACK/FILMS/GOLD200.FLM"), "rb").read()
    order = open(os.path.join(CARD, "FILMBACK/FILMS/ORDER.TXT"), "rb").read()
    mine, before = now + b"GRAIN 40\n", subprocess.run(["git", "-C", HERE, "show", "v0.3.0:films/GOLD200.FLM"], capture_output=True, check=False).stdout
    r, volume, *_ = whole(system, films={"GOLD200.FLM": mine, "ORDER.TXT": b"HP5.FLM\n"})
    kept = {n: open(f"{volume}/FILMBACK/FILMS/{n}", "rb").read() for n in ("GOLD200.FLM", "ORDER.TXT", "HP5.FLM")}
    check(r.returncode == 0 and kept["GOLD200.FLM"] == mine and kept["ORDER.TXT"] == b"HP5.FLM\n" and "You have changed GOLD200.FLM" in r.stdout, f"{system}: a film and an order that somebody changed stay, and it says so", r.stdout)
    if before:      # a copy without its history has no old version to try with
        r, volume, *_ = whole(system, films={"GOLD200.FLM": before})
        check(before != now and open(volume + "/FILMBACK/FILMS/GOLD200.FLM", "rb").read() == now and "changed" not in r.stdout, f"{system}: an old version of a film is replaced", r.stdout)
r = whole("Darwin", ran=True)[0]
check(r.returncode == 0 and "The card is ready" in r.stdout and "switch" not in r.stdout, "a card that Filmback has started from: no word about the switch", r.stdout)
for what, r in {
    "a disk inside the Mac": whole("Darwin", place="Internal", media="Fixed"),
    "a card that isn't FAT": whole("Darwin", fs="ExFAT", kind="other"),
    "a card in use": whole("Darwin", busy="1"),
    "a folder that is no card": whole("Darwin", arg="/tmp"),
    "a disk that doesn't start like a card": whole("Darwin", kind="other"),
    "a kit without its files": whole("Darwin", spoil=lambda d: shutil.rmtree(d + "/kit/card")),
    "a kit without its list of films": whole("Darwin", spoil=lambda d: os.remove(d + "/kit/films-known.txt")),
}.items():
    check(r[0].returncode != 0 and "Stopped" in r[0].stderr and r[2] == r[3], f"{what}: it stops, and the disk is untouched", r[0].stdout + r[0].stderr)
r = subprocess.run(["sh", SH, "/nowhere"], capture_output=True, text=True)
check(r.returncode != 0, "a card that isn't there is refused")
check.done()
