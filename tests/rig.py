"""rig.py - run the virtual 5D from a test.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import re
import shutil
import subprocess
import tempfile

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

    def __getattr__(self, name):
        try:
            return float(self.r[name]) if "." in self.r[name] else int(self.r[name])
        except KeyError:
            raise AttributeError(name) from None


def run(card, script, *options, timeout=600):
    """Switches the camera on with this card and carries out the script."""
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
