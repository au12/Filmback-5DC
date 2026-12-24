"""rig.py - run the virtual 5D from a test.

GPL-2.0-or-later. Part of Filmback.
"""
import hashlib
import os
import re
import shutil
import struct
import subprocess
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.environ.get("FB_OUT", os.path.join(HERE, "..", "build"))
VCAM = os.path.join(OUT, "vcam")


class Card:
    """A memory card: a folder that the virtual camera reads and writes."""

    def __init__(self, files=None):
        self.dir = tempfile.mkdtemp(prefix="fbcard-")
        for name, src in (files or {}).items():
            self.put(name, src)

    def path(self, name):
        return os.path.join(self.dir, name)

    def put(self, name, src):
        os.makedirs(os.path.dirname(self.path(name)), exist_ok=True)
        if isinstance(src, bytes):
            open(self.path(name), "wb").write(src)
        else:
            shutil.copyfile(src, self.path(name))

    def read(self, name):
        try:
            return open(self.path(name), "rb").read()
        except FileNotFoundError:
            return None

    def remove(self, name):
        if os.path.exists(self.path(name)):
            os.remove(self.path(name))

    def names(self, folder=""):
        try:
            return sorted(os.listdir(self.path(folder)))
        except FileNotFoundError:
            return []

    def close(self):
        shutil.rmtree(self.dir, ignore_errors=True)


class Run:
    """One switch-on: what happened."""

    def __init__(self, text, status):
        self.text, self.status = text, status
        last = [x for x in text.splitlines() if x.startswith("RESULT")]
        self.r = dict(re.findall(r"(\w+)=(\S+)", last[-1])) if last else {}
        self.why = last[-1].split("t=", 1)[1].split(" ", 1)[1] if last else text[-400:]
        # (the screen that should be open, the one that is)
        self.at = []
        for want, depth, stack in re.findall(r"^AT (\w+)\n\s*(\w+)\n\s*((?:\w{8}\s?)+)", text, re.M):
            top = int(stack.split()[int(depth, 16) - 1], 16)
            self.at.append((want, next((n for n, a in symbols().items() if a == top), hex(top))))

    def __getattr__(self, name):
        try:
            return float(self.r[name]) if "." in self.r[name] else int(self.r[name])
        except KeyError:
            raise AttributeError(name) from None


def symbols():
    if not symbols.known:
        for line in open(os.path.join(OUT, "filmback.nm")):
            a, _, n = line.split()
            symbols.known[n] = int(a, 16)
    return symbols.known


symbols.known = {}


def run(card, script, *options, timeout=600):
    """Switches the camera on with this card and carries out the script. A
    line "at NAME" in it looks which of Filmback's screens is open."""
    if "\nat " in script:
        s = symbols()
        script = re.sub(r"(?m)^at (\w+)$", lambda m: f"say AT {m[1]}\npeek {s['depth']:X} 1\npeek {s['stack']:X} 8", script)
    p = subprocess.run([VCAM, "--card", card.dir, *map(str, options)], input=script + "\n", text=True,
                       capture_output=True, timeout=timeout)
    if p.returncode == 2:
        raise SystemExit("vcam: " + p.stderr)
    return Run(p.stdout, p.returncode)


class Checks:
    """Counts what passed, and says what didn't."""

    def __init__(self, title):
        self.title, self.good, self.bad = title, 0, []

    def __call__(self, ok, what, more=""):
        if ok:
            self.good += 1
        else:
            self.bad.append(what)
            print(f"  FAILED: {what} {more}")
        return ok

    def done(self):
        print(f"{self.title}: {self.good} checks passed" + (f", {len(self.bad)} FAILED" if self.bad else ""))
        raise SystemExit(1 if self.bad else 0)


# ------------------------------------------------------------- Filmback

PHOTOS = os.path.join(OUT, "photos")
CARD = os.path.join(OUT, "card")
OPEN = "press trash\nwait 1500\n"           # a second of it is the start picture
# Develop, when Filmback asks first whether the camera will stay on
DEVELOP = "press set\nwait 200\npress set\n"
CLOSE = "press trash\nwait 500\n"


def small(i):
    return os.path.join(PHOTOS, f"s{i % 6}.cr2")


def fresh_card():
    c = Card()
    shutil.copytree(CARD, c.dir, dirs_exist_ok=True)
    os.makedirs(c.path("DCIM"), exist_ok=True)
    return c


def shots(n, start=0, wait=250):
    return "".join(f"shoot {small(start + i)}\nwait {wait}\n" for i in range(n))


def load_film(down=0, length=36, first=False):
    """From taking pictures to a loaded film and back. down: how far down
    the shelf the film is; length: 12, 24, 36, 72 or 0."""
    lengths = [12, 24, 36, 72, 0]
    s = OPEN
    if not first:
        s += "press right 1\nwait 100\n" if first is None else ""
    s += "press set\nwait 200\n"
    s += f"press wheel-down {down}\nwait 100\n" if down else ""
    s += "press set\nwait 1300\n"         # the shelf glides there, and the film comes out
    turn = lengths.index(length) - lengths.index(36)
    if turn:
        s += "press down\nwait 100\npress %s %d\nwait 100\npress up\nwait 100\n" % ("right" if turn > 0 else "left", abs(turn))
    return s + "press set\nwait 500\n" + CLOSE


class State:
    """What Filmback has written down: the newer of its two state files."""
    FIELDS = "number is_ length push film frames prints failed from_ to done seconds".split()

    def __init__(self, card):
        best = None
        for n in ("STATE1.DAT", "STATE2.DAT"):
            d = card.read("FILMBACK/" + n)
            if not d or len(d) < 20:
                continue
            magic, version, count, size, check = struct.unpack_from("<5I", d)
            if magic != 0x54534246 or len(d) != 20 + size or zlib.crc32(d[20:]) != check:
                continue
            if best is None or count > best[0]:
                best = (count, d[20:])
        self.count, d = best or (0, b"")
        self.ok = best is not None
        self.settings = d[:66]
        self.rolls = []
        self.proven = struct.unpack_from("<I", d, 68)[0] if d else 0
        for at in range(72, len(d), 52):
            r = dict(zip(self.FIELDS, struct.unpack_from("<HBBb25sHHHIIII", d, at)))
            r["film"] = r["film"].split(b"\0")[0].decode()
            if r["number"]:
                self.rolls.append(r)

    def roll(self, n):
        return next((r for r in self.rolls if r["number"] == n), None)


def setting(card, byte, value):
    """Changes one byte of the settings on the card, as Filmback would."""
    for n in ("STATE1.DAT", "STATE2.DAT"):
        d = card.read("FILMBACK/" + n)
        if d:
            s = bytearray(d[20:])
            s[byte] = value
            card.put("FILMBACK/" + n, d[:16] + struct.pack("<I", zlib.crc32(s)) + bytes(s))


def key(folder, number, adobe=0):
    return folder * 20000 + number * 2 + adobe


def hashes(card, ending=".CR2"):
    out = {}
    for root, _, files in os.walk(card.dir):
        for f in files:
            if f.endswith(ending):
                p = os.path.join(root, f)
                out[os.path.relpath(p, card.dir)] = hashlib.md5(open(p, "rb").read()).hexdigest()
    return out


def picture(data):
    """Decodes a JPEG completely; None if anything is wrong with it."""
    from io import BytesIO

    import numpy as np
    from PIL import Image
    try:
        im = Image.open(BytesIO(data))
        im.load()
        return np.asarray(im.convert("RGB"))
    except Exception:
        return None
