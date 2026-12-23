"""photos.py - makes the raws that the tests shoot with.

A handful of small ones, 640 x 432, that develop in a moment, and one of the
camera's full size. They are drawn, not photographed.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import mkraw  # noqa: E402

OUT = os.path.join(os.environ.get("FB_OUT", os.path.join(HERE, "..", "build")), "photos")


def path(name):
    return os.path.join(OUT, name + ".cr2")


def make():
    os.makedirs(OUT, exist_ok=True)
    if not os.path.exists(path("full")):
        data, _ = mkraw.make_cr2(mkraw.test_card(), 200, seed=5)
        open(path("full"), "wb").write(data)
    keep = mkraw.IMG_W, mkraw.IMG_H
    mkraw.set_size(640, 432)
    for i in range(6):
        if os.path.exists(path(f"s{i}")):
            continue
        img = mkraw.test_card()
        img[:, :] *= np.array([[1, 1, 1], [1.2, 1, .8], [.7, 1, 1.3], [.4, .4, .4], [2, 2, 2], [1, .7, .7]][i], np.float32)
        data, _ = mkraw.make_cr2(img, [100, 200, 400, 800, 1600, 3200][i], seed=i + 1, ifds_first=bool(i & 1), small_preview=True)
        open(path(f"s{i}"), "wb").write(data)
    mkraw.set_size(*keep)


if __name__ == "__main__":
    make()
    for n in sorted(os.listdir(OUT)):
        print(n, os.path.getsize(os.path.join(OUT, n)))
