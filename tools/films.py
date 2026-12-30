#!/usr/bin/env python3
"""films.py - the films of this camera are those of https://github.com/au12/Filmback.

    films.py test                 the copies are as they came, this camera's engine knows every word in
                                  them, and each film looks here as it does on the other cameras
    films.py test --quick         the same without developing anything
    films.py newer                says whether there is a newer version of the films
    films.py update [--from DIR]  fetches it (or takes a copy of that repository on this computer)
    films.py changed              the films that look different from those in the last commit
    films.py notes BEFORE AFTER   the text of the pull request; BEFORE and AFTER are commits
    films.py measure DIR          this camera's colors of every film, for Filmback's own tools

This file is the same for every camera. What differs is in chart.py beside it. It comes from Filmback's
camera/films.py: change it there. An update brings recipes and colors, never a program.

GPL-2.0-or-later. Part of Filmback.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FILMS = os.path.join(ROOT, "films")
HOME = "https://github.com/au12/Filmback"
RESULT = os.path.join(ROOT, "build", "look.json")

# How far this camera may be from the colors in films/look, in CIEDE2000. Those are the middle of all
# cameras, so two of them are at most twice as far from each other. About 1 is the least that one can see; Portra 160 and 400 are 2.9 apart.
MEAN, MOST, EVERYDAY = .5, 1.5, 2.0     # on average; 95 of 100 patches; each gray, skin, sky and leaf

FILM = re.compile(r"[A-Z0-9_-]{1,8}\.FLM")
OTHERS = {"ORDER.TXT", "LICENSE.md", "SHIPPED.TXT", "look/PATCHES.CSV"}

# The words of a recipe: how many numbers, and from where to where. docs/recipes.md of Filmback explains them.
WORDS = {"NAME": 19, "DESC": 55, "MAKER": 19, "WORDS": 15}
ONE_OF = {"KIND": "NEGATIVE SLIDE BW CINE", "WB": "AS_SHOT DAYLIGHT SHADE CLOUDY TUNGSTEN FLUORESCENT FLASH"}
NUMBERS = {"ISO": (1, 1, 12800), "ACCENT": (3, 0, 255), "ACCENT2": (3, 0, 255), "ACCENT3": (3, 0, 255), "LABEL": (1, 0, 39),
           "EXPOSURE": (1, -3, 3), "CONTRAST": (1, 40, 200), "LAYERS": (9, -200, 300), "MIX": (9, -200, 300), "FADE": (2, -50, 100), "SAT": (1, 0, 400),
           "HUE_SAT": (6, 0, 400), "HUE_ROT": (6, -120, 120), "HUE_LUM": (6, 0, 400), "SPLIT_SH": (3, -255, 255), "SPLIT_HI": (3, -255, 255),
           "BW": (3, -200, 300), "HALATION": (3, 0, 400), "HAL_TINT": (3, 0, 255), "GRAIN": (1, 0, 100), "GRAIN_SIZE": (1, 0, 100), "SHARP": (1, 0, 100)}
CURVES = {"CURVE", "CURVE_R", "CURVE_G", "CURVE_B"}
LABEL_ONLY = {"NAME", "DESC", "MAKER", "WORDS", "ISO", "KIND", "ACCENT", "ACCENT2", "ACCENT3", "LABEL"}      # on the cartridge, not in the print


class Wrong(Exception):
    pass


def read(path):
    with open(path, "rb") as f:
        return f.read()


# ---------------------------------------------------------------- recipes

def lines(text):
    """The words of a recipe and what stands behind them."""
    for n, line in enumerate(text.decode("ascii").splitlines(), 1):
        line = line.split("#")[0].split(None, 1)
        if line:
            yield n, line[0], line[1].strip() if len(line) > 1 else ""


def look_of(text):
    """What of a recipe can be seen in a print. Two films with the same are the same film."""
    return hashlib.sha256("\n".join(f"{k} {' '.join(v.split())}" for _, k, v in lines(text) if k not in LABEL_ONLY).encode()).hexdigest()[:16]


def mistakes(text):
    """The camera is kind to people's own films: it passes over words that it doesn't know and pulls numbers
    into their range. In a film that comes with Filmback either would be a mistake that nobody sees."""
    bad, seen = [], set()
    try:
        everything = list(lines(text))
    except UnicodeDecodeError:
        return ["letters that the camera doesn't have"]
    for n, key, value in everything:
        say = lambda what, n=n, key=key: bad.append(f"line {n}, {key}: {what}")
        if key in seen:
            say("twice")
        seen.add(key)
        if key in WORDS:
            if not 0 < len(value) <= WORDS[key]:
                say(f"1 to {WORDS[key]} letters")
        elif key in ONE_OF:
            if value not in ONE_OF[key].split():
                say("one of " + ONE_OF[key])
        elif key in NUMBERS or key in CURVES:
            try:
                v = [float(x) for x in value.split()]
            except ValueError:
                say("not a number")
                continue
            if key in CURVES:
                x, y = v[::2], v[1::2]
                if len(x) != len(y) or not 2 <= len(x) <= 20 or sorted(set(x)) != x or min(v) < 0 or max(v) > 255:
                    say("2 to 20 pairs from 0 to 255, each further right than the last")
                continue
            count, low, high = NUMBERS[key]
            if len(v) != count or min(v) < low or max(v) > high:
                say(f"{count} from {low} to {high}")
            elif count == 9 and min(sum(v[i:i + 3]) for i in (0, 3, 6)) < 20:
                say("each row of three has to add up to 20 or more")
            elif key == "HALATION" and (v[1] > 254 or not 1 <= v[2] <= 41):
                say("a threshold up to 254, a radius from 1 to 41")
        else:
            say("no such word")
    if "NAME" not in seen:
        bad.append("no NAME")
    return bad


def check_folder(folder):
    """What has to be true of a folder of films, wherever it comes from. Returns the names of its files."""
    names = []
    for at, folders, files in os.walk(folder):
        for f in files + [d for d in folders if os.path.islink(os.path.join(at, d))]:
            path = os.path.join(at, f)
            name = os.path.relpath(path, folder).replace(os.sep, "/")
            if name == "SOURCE":
                continue
            if name not in OTHERS and not FILM.fullmatch(name) and not (name.startswith("look/") and FILM.fullmatch(name[5:].replace(".CSV", ".FLM"))):
                raise Wrong(f"{name} doesn't belong there. A film's name has 8 capital letters at most, and .FLM")
            if os.path.islink(path) or os.path.getsize(path) > 65536:
                raise Wrong(f"{name} is not a small file")
            names.append(name)
    films = sorted(n for n in names if FILM.fullmatch(n))
    if missing := OTHERS - set(names):
        raise Wrong(f"{', '.join(sorted(missing))} not found")
    order = read(os.path.join(folder, "ORDER.TXT")).decode("ascii").split()
    if sorted(order) != films:
        raise Wrong(f"ORDER.TXT and the films differ: {', '.join(sorted(set(order) ^ set(films))) or 'one is there twice'}")
    shipped = read(os.path.join(folder, "SHIPPED.TXT")).decode("ascii").splitlines()
    for f in films:
        text = read(os.path.join(folder, f))
        if bad := mistakes(text):
            raise Wrong(f"{f}: {'; '.join(bad)}")
        if cksum(text) + " " + f not in shipped:
            raise Wrong(f"{f}: this version is not in SHIPPED.TXT. In Filmback, make look puts it there")
        made_for, _ = colors(folder, f)
        if made_for != look_of(text):
            raise Wrong(f"{f}: the colors in look/ belong to another version of it. In Filmback, make look makes them anew")
    if extra := {n[5:-4] for n in names if n.startswith("look/")} - {f[:-4] for f in films} - {"PATCHES"}:
        raise Wrong(f"colors of films that aren't there: {', '.join(sorted(extra))}")
    return sorted(names)


def cksum(data):
    """What the program cksum says: the card script has nothing better on every computer."""
    crc, n = 0, len(data)
    tail = bytearray()
    while n:
        tail.append(n & 255)
        n >>= 8
    for b in data + bytes(tail):
        crc ^= b << 24
        for _ in range(8):
            crc = (crc << 1 ^ 0x04C11DB7 if crc & 0x80000000 else crc << 1) & 0xFFFFFFFF
    return f"{crc ^ 0xFFFFFFFF} {len(data)}"


# ----------------------------------------------------------------- colors

def patches(folder=FILMS):
    """Their names, their groups, and the light of each: red, green, blue, where 1 fills the sensor."""
    rows = [r.split(",") for r in read(os.path.join(folder, "look", "PATCHES.CSV")).decode("ascii").splitlines() if not r.startswith("#")]
    return [r[0] for r in rows], [r[1] for r in rows], [[float(x) for x in r[2:5]] for r in rows]


def colors(folder, film):
    """What a film makes of the patches, in CIE Lab, and the look that this was measured from."""
    head, *rows = read(os.path.join(folder, "look", film[:-4] + ".CSV")).decode("ascii").splitlines()
    return head.split()[1], [[float(x) for x in r.split(",")] for r in rows]


def distance(a, b):
    """CIEDE2000 between two lists of Lab colors."""
    import numpy as np
    (l1, a1, b1), (l2, a2, b2) = np.asarray(a, float).T, np.asarray(b, float).T
    c = (np.hypot(a1, b1) + np.hypot(a2, b2)) / 2
    g = .5 * (1 - np.sqrt(c ** 7 / (c ** 7 + 25. ** 7)))
    a1, a2 = a1 * (1 + g), a2 * (1 + g)
    c1, c2 = np.hypot(a1, b1), np.hypot(a2, b2)
    h1, h2 = np.degrees(np.arctan2(b1, a1)) % 360, np.degrees(np.arctan2(b2, a2)) % 360
    gray = c1 * c2 == 0
    turn = np.where(gray, 0, (h2 - h1 + 180) % 360 - 180)
    dl, dc, dh = l2 - l1, c2 - c1, 2 * np.sqrt(c1 * c2) * np.sin(np.radians(turn / 2))
    l, c, h = (l1 + l2) / 2, (c1 + c2) / 2, np.where(gray, h1 + h2, (h1 + turn / 2) % 360)
    t = 1 - .17 * np.cos(np.radians(h - 30)) + .24 * np.cos(np.radians(2 * h)) + .32 * np.cos(np.radians(3 * h + 6)) - .2 * np.cos(np.radians(4 * h - 63))
    sl, sc, sh = 1 + .015 * (l - 50) ** 2 / np.sqrt(20 + (l - 50) ** 2), 1 + .045 * c, 1 + .015 * c * t
    r = -2 * np.sqrt(c ** 7 / (c ** 7 + 25. ** 7)) * np.sin(np.radians(60 * np.exp(-((h - 275) / 25) ** 2)))
    return np.sqrt((dl / sl) ** 2 + (dc / sc) ** 2 + (dh / sh) ** 2 + r * dc / sc * dh / sh)


def lab(picture, across, down):
    """A print of the patches to one Lab color for each: the middle of the patch, on average, as light."""
    import numpy as np
    from PIL import Image
    im = np.asarray(Image.open(picture).convert("RGB").resize((across * 40, down * 40), Image.BOX)) / 255
    im = np.where(im <= .04045, im / 12.92, ((im + .055) / 1.055) ** 2.4)
    im = im.reshape(down, 40, across, 40, 3)[:, 10:30, :, 10:30].mean((1, 3)).reshape(-1, 3)
    xyz = im @ np.array([[.4124564, .2126729, .0193339], [.3575761, .7151522, .1191920], [.1804375, .0721750, .9503041]]) / [.95047, 1, 1.08883]
    f = np.where(xyz > .008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[:, 1] - 16, 500 * (f[:, 0] - f[:, 1]), 200 * (f[:, 1] - f[:, 2])], 1)


def measure(folder=FILMS):
    """Every film's colors as this camera prints them, without grain and glow."""
    import numpy as np
    sys.path.insert(0, HERE)
    import chart
    across, down = 16, 12
    light = np.array(patches(folder)[2], np.float32).reshape(down, across, 3)
    films = sorted(f for f in os.listdir(folder) if FILM.fullmatch(f))
    with tempfile.TemporaryDirectory() as t:
        raw = chart.raw(light, t)

        def one(film):
            out = os.path.join(t, film + ".jpg")
            chart.develop(os.path.join(folder, film), raw, out)
            return film, np.round(lab(out, across, down), 2)
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            return dict(pool.map(one, films))


# ---------------------------------------------------------- what can be asked

def source():
    """The version and the commit that the films here are from, and what each file was."""
    head, *rows = read(os.path.join(FILMS, "SOURCE")).decode("ascii").splitlines()
    _, version, commit = head.split()
    return version, commit, {r.split("  ", 1)[1]: r.split("  ", 1)[0] for r in rows}


def test(quick):
    import glob
    version, commit, was = source()
    names = check_folder(FILMS)
    now = {n: hashlib.sha256(read(os.path.join(FILMS, n))).hexdigest() for n in names}
    if other := sorted(n for n in set(now) | set(was) if now.get(n) != was.get(n)):
        raise Wrong(f"{', '.join(other)}: not as in Filmback {version}. Films are changed in {HOME}, for all cameras at once")
    # does the engine here know every word that the films use, and have every cartridge?
    engine = b"".join(read(f) for f in glob.glob(os.path.join(ROOT, "engine", "*.[ch]"))).decode()
    known, designs = set(re.findall(r'is\(key, "([A-Z_0-9]+)"\)', engine)), int(re.search(r"define FB_LABELS (\d+)", engine).group(1))
    for f in filter(FILM.fullmatch, names):
        for _, key, value in lines(read(os.path.join(FILMS, f))):
            if key not in known or key == "LABEL" and int(value) >= designs:
                raise Wrong(f"{f}: this camera doesn't know {key} {value}. Teach its engine first")
    print(f"films: {len(list(filter(FILM.fullmatch, names)))} films, as in Filmback {version} ({commit[:7]})")
    if quick:
        return
    name, group, _ = patches()
    result, bad = {}, []
    for film, seen in measure().items():
        d = distance(colors(FILMS, film)[1], seen)
        close = [(x, n) for x, n, g in zip(d, name, group) if g != "color"]
        mean, most, worst = float(d.mean()), float(sorted(d)[int(len(d) * .95)]), max(close)
        result[film] = {"mean": mean, "most": most, "everyday": float(worst[0]), "patch": worst[1], "worst": float(d.max()), "which": name[int(d.argmax())]}
        ok = mean <= MEAN and most <= MOST and worst[0] <= EVERYDAY
        bad += [] if ok else [film]
        print(f"{'  ' if ok else '! '}{film:12} mean {mean:.2f}   95 of 100 under {most:.2f}   everyday {worst[0]:.2f} ({worst[1]})   worst {d.max():.2f} ({name[int(d.argmax())]})")
    os.makedirs(os.path.dirname(RESULT), exist_ok=True)
    with open(RESULT, "w") as f:
        json.dump(result, f)
    if bad:
        raise Wrong(f"{', '.join(bad)}: too different from the other cameras. The limits are {MEAN}, {MOST} and {EVERYDAY}. Don't change the film: look for what differs in this camera")
    print("films: all look as on the other cameras")


def fetch(to):
    """The newest version, with its commit."""
    r = subprocess.run(["git", "clone", "-q", "--depth", "1", HOME, to], env={**os.environ, "GIT_TERMINAL_PROMPT": "0"}, capture_output=True, text=True, check=False)
    if r.returncode:
        raise Wrong(f"{HOME} can't be read: {r.stderr.strip()}")


def head(folder):
    version = read(os.path.join(folder, "VERSION")).decode("ascii").strip()
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise Wrong(f"odd version {version!r}")
    return version, subprocess.run(["git", "-C", folder, "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()


def order(version):
    return [int(x) for x in version.split(".")]


def update(folder):
    version, commit = head(folder)
    if subprocess.run(["git", "-C", folder, "status", "--porcelain", "films", "VERSION"], capture_output=True, text=True, check=True).stdout:
        raise Wrong("that copy of Filmback has changes that aren't committed")
    new = os.path.join(folder, "films")
    names = check_folder(new)
    old = source()[2] if os.path.exists(os.path.join(FILMS, "SOURCE")) else {}
    os.makedirs(os.path.join(FILMS, "look"), exist_ok=True)
    for n in set(old) - set(names):
        os.remove(os.path.join(FILMS, n))
    for n in names:
        shutil.copyfile(os.path.join(new, n), os.path.join(FILMS, n))
    with open(os.path.join(FILMS, "SOURCE"), "w") as f:
        f.write(f"Filmback {version} {commit}\n" + "".join(f"{hashlib.sha256(read(os.path.join(new, n))).hexdigest()}  {n}\n" for n in names))
    notes = read(os.path.join(folder, "CHANGELOG.md")).decode()
    os.makedirs(os.path.dirname(RESULT), exist_ok=True)
    with open(os.path.join(os.path.dirname(RESULT), "films-changes.md"), "w") as f:
        f.write(notes)
    print(f"films: now those of Filmback {version} ({commit[:7]})")


def before(name, commit="HEAD"):
    r = subprocess.run(["git", "-C", ROOT, "show", f"{commit}:films/{name}"], capture_output=True, check=False)
    return None if r.returncode else r.stdout


def changed(commit="HEAD"):
    """The films that make other prints than those in that commit, and new ones."""
    return [f for f in read(os.path.join(FILMS, "ORDER.TXT")).decode().split() if (was := before(f, commit)) is None or look_of(was) != look_of(read(os.path.join(FILMS, f)))]


def notes(old, new):
    """The text of the pull request."""
    sys.path.insert(0, HERE)
    import chart
    version = source()[0]
    was = before("SOURCE", old).decode().split()[1]
    with open(RESULT) as f:
        result = json.load(f)
    out = [f"The films of [Filmback {version}]({HOME}). This camera had those of {was}.", ""]
    with open(os.path.join(os.path.dirname(RESULT), "films-changes.md")) as f:
        for part in re.split(r"(?m)^(?=## v)", f.read())[1:]:
            v = re.match(r"## v(\d+\.\d+\.\d+)", part)
            if v and order(was) < order(v[1]) <= order(version):
                out += [re.sub(r"(?m)^#", "###", part).strip(), ""]
    films = changed(old)
    if films:
        out += ["## What it does to a print", "", "| Film | Before | After |", "|---|---|---|"]
        for f in films:
            name = next(v for _, k, v in lines(read(os.path.join(FILMS, f))) if k == "NAME")
            at = f"{chart.REPO.replace('github.com', 'raw.githubusercontent.com')}/%s/docs/films/{f[:-4].lower()}.jpg"
            text = "new"
            if before(f, old) is not None:
                rows = before(f"look/{f[:-4]}.CSV", old).decode().splitlines()[1:]
                d = distance([[float(x) for x in r.split(",")] for r in rows], colors(FILMS, f)[1])
                text = f"{d.mean():.1f} different, up to {d.max():.1f}"
            out.append(f"| **{name}**<br>{text} | " + ("" if text == "new" else f"![before]({at % old})") + f" | ![after]({at % new}) |")
        out += ["", "The numbers are CIEDE2000 over 192 colors. About 1 is the least that one can see; Portra 160 and Portra 400 are 2.9 apart. Grain and glow are not in them: look at the pictures.", ""]
    else:
        out += ["No film looks different.", ""]
    gone = [n for n in subprocess.run(["git", "-C", ROOT, "ls-tree", "--name-only", f"{old}:films"], capture_output=True, text=True, check=True).stdout.split() if FILM.fullmatch(n) and not os.path.exists(os.path.join(FILMS, n))]
    if gone:
        out += [f"**Gone:** {', '.join(gone)}. A roll that has one of them loaded needs another film.", ""]
    far = max(result.values(), key=lambda r: r["mean"])
    out += ["## Checked", "", f"- Every test of this repository has passed with these films. {chart.SEEN}",
            f"- All {len(result)} films look here as on the other cameras: at most {far['mean']:.2f} from the middle of them on average. The limit is {MEAN}.", "",
            "## Before you merge", "",
            "- A roll that isn't developed yet gets the new look. The release that brings this should say: develop your rolls before you update.",
            "- Merging releases nothing. It goes out with this camera's next version; that needs a line in `CHANGELOG.md`.",
            *(f"- `{f}` is new: `docs/films.md` needs a few words about it." for f in films if before(f, old) is None)]
    print("\n".join(out))


def main():
    what, *rest = sys.argv[1:] or ["help"]
    if what == "test":
        test("--quick" in rest)
    elif what in ("newer", "update"):
        with tempfile.TemporaryDirectory() as t:
            folder = rest[rest.index("--from") + 1] if "--from" in rest else t + "/filmback"
            if "--from" not in rest:
                fetch(folder)
            version, here = head(folder)[0], source()[0] if os.path.exists(os.path.join(FILMS, "SOURCE")) else "0.0.0"
            if what == "update":
                update(folder)
            elif order(version) > order(here):
                print(version)
    elif what == "changed":
        print(" ".join(changed()))
    elif what == "notes" and len(rest) == 2:
        notes(*rest)
    elif what == "measure" and len(rest) == 1:
        os.makedirs(rest[0], exist_ok=True)
        for film, seen in measure(os.environ.get("FILMS", FILMS)).items():
            with open(os.path.join(rest[0], film[:-4] + ".CSV"), "w") as f:
                f.write("".join(f"{l:.2f},{a:.2f},{b:.2f}\n" for l, a, b in seen))
    else:
        print(__doc__.strip())
        sys.exit(what != "help")


if __name__ == "__main__":
    try:
        main()
    except Wrong as e:
        print(f"films: {e}", file=sys.stderr)
        sys.exit(1)
