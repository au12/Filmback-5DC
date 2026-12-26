"""chart.py - what films.py has to know about this camera: how to make a raw of color patches, and how to
develop it. GPL-2.0-or-later. Part of Filmback.
"""
import os
import subprocess

import numpy as np

import mkraw

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
REPO = "https://github.com/au12/Filmback-5DC"
SEEN = "They ran in the virtual 5D; nobody has seen them on a real one yet."


def raw(light, folder):
    """A raw as the 5D writes it. light: rows of patches, each red, green, blue, where 1 fills the sensor."""
    w, h, keep = 1920, 1440, (mkraw.IMG_W, mkraw.IMG_H)
    mkraw.set_size(w, h)
    data, _ = mkraw.make_cr2(np.repeat(np.repeat(light, h // light.shape[0], 0), w // light.shape[1], 1), 100, small_preview=True)
    mkraw.set_size(*keep)
    path = os.path.join(folder, "chart.cr2")
    with open(path, "wb") as f:
        f.write(data)
    return path


def develop(film, raw_, out):
    subprocess.run([os.path.join(ROOT, "build", "fbdev"), film, raw_, out, "--no-grain", "--no-glow"], check=True, capture_output=True)
