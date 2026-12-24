#!/usr/bin/env python3
"""web.py - does the Film Lab's page make the same prints as the camera? Its
engine is the camera's, built for the browser. fbdev stands in for the camera:
app.py holds those two together.

Needs clang, wasm-ld and node; without them it says so and passes.
GPL-2.0-or-later. Part of Filmback.
"""
import glob
import os
import shutil
import subprocess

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
out = os.path.join(OUT, "web.jpg")
for i, film in enumerate(films):
    for photo in [small(i)] + ([PHOTOS + "/full.cr2"] if i % 7 == 0 else []):
        subprocess.run([os.path.join(OUT, "fbdev"), film, photo, out, "--seed", str(i + 1)], check=True, capture_output=True)
        r = subprocess.run(["node", os.path.join(ROOT, "web/test.mjs"), site, photo, film, out, str(i + 1)], capture_output=True, text=True)
        check(r.returncode == 0, f"{os.path.basename(film)}, {os.path.basename(photo)}: the same print, dot for dot", r.stdout + r.stderr[-400:])
page = open(site + "/index.html").read()
check("@VERSION@" not in page, "the page says which version it is")
listed = open(site + "/films/list.txt").read().split()
check(sorted(x for x in listed if x.endswith(".FLM")) == [os.path.basename(f) for f in films], "every film is on its shelf", listed)
check.done()
