#!/usr/bin/env python3
"""web.py - does the Film Lab's page make the same prints as the camera? Its
engine is the camera's, built for the browser. fbdev stands in for the camera:
app.py holds those two together.

Needs clang, wasm-ld and node; without them it says so and passes.
GPL-2.0-or-later. Part of Filmback.
"""
import glob
import os
import re
import shutil
import subprocess
import zipfile
from concurrent.futures import ThreadPoolExecutor

import photos
from rig import HERE, OUT, PHOTOS, Checks, small

check = Checks("web")
need = [n for n in ("clang", "node") if not shutil.which(n)]
if not need and subprocess.run(["clang", "-print-prog-name=wasm-ld"], capture_output=True, text=True).stdout.strip() == "wasm-ld" and not shutil.which("wasm-ld"):
    need = ["wasm-ld"]
if need:
    print("web: left out, there is no", " and no ".join(need))
    raise SystemExit(0)
photos.make()
ROOT = os.path.join(HERE, "..")
site = os.path.join(OUT, "site")
r = subprocess.run(["sh", os.path.join(ROOT, "web/build.sh"), site], capture_output=True, text=True)
check(r.returncode == 0 and "warning" not in r.stderr, "the page builds", r.stderr[-800:])
films = sorted(glob.glob(os.path.join(ROOT, "films/*.FLM")))


def same(job):
    """Both make a print. extra: brightness, white balance, evened out, date."""
    i, film, photo, extra = job
    out = os.path.join(OUT, f"web{i}{os.path.basename(photo)}.jpg")
    ev, wb, even, stamp = extra
    flags = ["--ev", str(ev / 100), "--stamp", str(stamp)] + ["--wb", "film"] * wb + ["--auto"] * even
    subprocess.run([os.path.join(OUT, "fbdev"), film, photo, out, "--seed", str(i + 1)] + (flags if any(extra) else []), check=True, capture_output=True)
    r = subprocess.run(["node", TEST, "print", site, photo, film, out, str(i + 1)] + [str(x) for x in extra], capture_output=True, text=True)
    os.remove(out)
    return r.returncode == 0, f"{os.path.basename(film)}, {os.path.basename(photo)}, {extra}: the same print, dot for dot", r.stdout + r.stderr[-400:]


TEST = os.path.join(ROOT, "web/test.mjs")
plain = (0, 0, 0, 0)
jobs = [(i, film, photo, plain) for i, film in enumerate(films) for photo in [small(i)] + ([PHOTOS + "/full.cr2"] if i % 7 == 0 else [])]
jobs += [(30 + i, films[i * 3], small(i), extra) for i, extra in enumerate([(33, 0, 0, 1), (-100, 1, 0, 2), (0, 0, 1, 3), (66, 1, 1, 0)])]
with ThreadPoolExecutor(4) as pool:
    for ok, name, more in pool.map(same, jobs):
        check(ok, name, more)
full = PHOTOS + "/full.cr2"
out = os.path.join(OUT, "web.jpg")
subprocess.run([os.path.join(OUT, "fbdev"), films[0], full, out], check=True, capture_output=True)
r = subprocess.run(["node", TEST, "page", site, full, out], capture_output=True, text=True)
check(r.returncode == 0, "the page's own parts", r.stdout + r.stderr[-800:])
with zipfile.ZipFile(os.path.join(OUT, "web.zip")) as z:
    check(z.testzip() is None and z.namelist() == ["Gold 200/IMG_0000.JPG", "Gold 200/IMG_0001.JPG"] and z.read("Gold 200/IMG_0001.JPG") == b"two and more", "a zip that others can read")

# and used like a person does, where there is a browser
r = subprocess.run(["node", os.path.join(ROOT, "web/ui.cjs"), site, small(0), small(1), small(2), full], capture_output=True, text=True)
if r.returncode == 77:
    print("web: the page was not tried in a browser, there is no playwright")
else:
    check(r.returncode == 0, "the page in a browser", r.stdout + r.stderr[-800:])
    if r.returncode == 0:
        with zipfile.ZipFile(os.path.join(OUT, "roll.zip")) as z:
            check(z.testzip() is None and len(z.namelist()) == 3, "a roll from the page", z.namelist())
page = open(site + "/index.html").read()
check("@VERSION@" not in page, "the page says which version it is")
listed = open(site + "/films/list.txt").read().split()
check(sorted(x for x in listed if x.endswith(".FLM")) == [os.path.basename(f) for f in films], "every film is on its shelf", listed)
script = open(site + "/lab.js").read()
wanted = set(re.findall(r'\$\("([\w-]+)"\)', script)) - {"all"}      # that one is made by the page
check(not [x for x in wanted if f'id="{x}"' not in page], "everything that the page asks for is there", [x for x in wanted if f'id="{x}"' not in page])
for name in re.findall(r'\["(\w+)", "', script.partition("SAMPLES = ")[2].partition(";")[0]):
    check(os.path.exists(f"{site}/photos/{name}.jpg") and os.path.exists(f"{site}/photos/small/{name}.jpg"), f"the sample {name} is there")
check.done()
