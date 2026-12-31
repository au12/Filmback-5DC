#!/usr/bin/env python3
"""release.py - what a published Filmback says about itself, and whether its zip is whole.

    release.py about NAME CAMERA FIRMWARE [LANTERN]
                                  the text of FILMBACK/VERSION.TXT on the card. NAME is the repository's,
                                  LANTERN the version and the commit of the Magic Lantern that comes with it
    release.py check ZIP          is everything in there that a card needs, and nothing else?
    release.py released           says the version if this commit has to be published: VERSION has a dated
                                  section in CHANGELOG.md. Whether there is a tag yet is for the workflow to ask

VERSION.TXT is for programs on a computer or a phone that look at a card or a zip. The camera never reads it.
One "key value" a line; whoever reads it passes over keys that it doesn't know.

This file is the same in every repository of Filmback. It comes from Filmback's camera/release.py: change it there.

GPL-2.0-or-later. Part of Filmback.
"""
import hashlib
import os
import re
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
KEYS = {"version": r"\d+\.\d+\.\d+(-[a-z0-9]+)?", "camera": r"[A-Za-z0-9]+", "firmware": r"\d+\.\d+\.\d+", "films": r"\d+\.\d+\.\d+",
        "source": r"https://github\.com/au12/\S+ ([0-9a-f]{40}|unknown)", "lantern": r"\d+\.\d+ [0-9a-f]{40}"}
# What each kind of zip has to have on the card, and beside it. The names count, large letters or small.
PAPERS = {"READ-ME-FIRST.txt", "LICENSE-films.md", "films-known.txt"}
PROGRAM = PAPERS | {"prepare-card.sh", "LICENSE", "LICENSE-letters.txt"}
CARDS = {"5D": ({"AUTOEXEC.BIN", "FILMBACK/FILMBACK.BIN"}, PROGRAM | {"ml-installer/5dc.111.ML_INSTALL.fir", "ml-installer/READ-ME.txt"}),
         "R": ({"autoexec.bin", "ML/modules/filmback.mo", "ML/modules/R_180.sym", "ML/SETTINGS/filmback.en", "FILMBACK/FILMS.PAK", "FILMBACK/SAMPLE.NEG"}, PROGRAM | {"SOURCES.txt"}),
         "any": (set(), PAPERS | {"VERSION.TXT"})}
# Magic Lantern's own installer for the first 5D, beside the card and never on it: this very file, and no other .fir.
INSTALLER = "045f1f183d732741122aae70be5a6be6afcce854eb526fcc79bb64e0232da847"
# Never in a zip: Canon's firmware, anybody's photos, and what a camera has written.
NEVER = re.compile(r"(^|/)(ROM[^/]*\.BIN|[^/]*\.(FIR|CR2|CR3|JPG|JPEG|ZIP|LOG)|(STATE|MARKS|LOG)[^/]*\.(DAT|TXT)|REPORT\.TXT|HOME\.DAT|FILMS\.IDX|\.[^/]*|__MACOSX)(/|$)", re.I)
FILM = re.compile(r"FILMBACK/FILMS/[A-Z0-9_-]{1,8}\.FLM")


def text(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def about(name, camera, firmware="", lantern=""):
    """The commit is the one that is checked out. Films in their own repository are their own version."""
    git = subprocess.run(["git", "-C", ROOT, "rev-parse", "HEAD"], capture_output=True, text=True, check=False)
    source = os.path.join(ROOT, "films", "SOURCE")
    films = text("films", "SOURCE").split()[1] if os.path.exists(source) else text("VERSION").strip()
    lines = ["Filmback", f"version {text('VERSION').strip()}", f"camera {camera}", f"firmware {firmware}", f"films {films.lstrip('v')}",
             f"source https://github.com/au12/{name} {git.stdout.strip() or 'unknown'}", f"lantern {lantern.replace('v', '', 1)}"]
    return "".join(x + "\n" for x in lines if not x.endswith(" "))


def check(path):
    bad = []
    top = os.path.basename(path)[:-4]
    with zipfile.ZipFile(path) as z:
        if broken := z.testzip():
            return [f"{broken} is damaged"]
        files = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
    if other := [n for n in files if not n.startswith(top + "/")]:
        return [f"everything has to be in the folder {top}, but {other[0]} isn't"]
    files = {n[len(top) + 1:]: b for n, b in files.items()}
    card = {n[5:]: b for n, b in files.items() if n.startswith("card/")}
    beside = {n for n in files if not n.startswith("card/")}

    words = files.get("VERSION.TXT") or card.get("FILMBACK/VERSION.TXT")
    if not words:
        return ["VERSION.TXT is missing"]
    head, *rows = words.decode("ascii").splitlines()
    says = dict(r.split(" ", 1) for r in rows)
    kind = says.get("camera")
    if head != "Filmback" or kind not in CARDS or len(says) != len(rows):
        return [f"VERSION.TXT is not in order: {words!r}"]
    need = {"version", "camera", "films", "source"} | (set() if kind == "any" else {"firmware"}) | ({"lantern"} if kind == "R" else set())
    if set(says) != need or any(not re.fullmatch(KEYS[k], v) for k, v in says.items()):
        bad.append(f"VERSION.TXT is not in order: {says}")
    if not top.endswith("-" + says.get("version", "?")):
        bad.append(f"{top} and version {says.get('version')} in VERSION.TXT differ")

    must, papers = CARDS[kind]
    bad += [f"card/{n} is missing" for n in sorted(must - set(card))] + [f"{n} is missing" for n in sorted(papers - beside)]
    bad += [f"{n} doesn't belong there" for n in sorted(beside - papers)]
    bad += [f"{n} isn't the installer that is known" for n in sorted(beside & papers) if n.endswith(".fir") and hashlib.sha256(files[n]).hexdigest() != INSTALLER]
    bad += [f"card/{n} doesn't belong on a card" for n in sorted(card) if NEVER.search(n)]
    bad += [f"card/{n} is empty" for n in must if not card.get(n, b"-") and not n.endswith(".en")]
    if len({n.upper() for n in card}) != len(card):
        bad.append("two files have the same name, but for large and small letters")
    if kind != "R" and (more := [n for n in sorted(card) if n not in must | {"FILMBACK/VERSION.TXT", "FILMBACK/FILMS/ORDER.TXT"} and not FILM.fullmatch(n)]):
        bad.append(f"card/{more[0]} doesn't belong on a card")

    films = sorted(n[15:] for n in card if FILM.fullmatch(n))
    order = card.get("FILMBACK/FILMS/ORDER.TXT", b"").decode("ascii").split()
    if not films or sorted(order) != films:
        bad.append("the films and ORDER.TXT differ")
    known = files.get("films-known.txt", b"").decode("ascii").splitlines()
    sys.path.insert(0, HERE)
    from films import cksum
    for f in films:
        if f"{cksum(card['FILMBACK/FILMS/' + f])} {f}" not in known:
            bad.append(f"films-known.txt doesn't know this {f}")
    return bad


def main(args):
    if args[:1] == ["about"] and 3 <= len(args) <= 5:
        sys.stdout.write(about(*args[1:]))
    elif args[:1] == ["check"] and len(args) == 2:
        if bad := check(args[1]):
            print("\n".join("WRONG " + b for b in bad))
            return 1
        print(f"{args[1]}: whole")
    elif args == ["released"]:
        version = text("VERSION").strip()
        if re.search(rf"(?m)^## v{re.escape(version)} — 20\d\d-\d\d-\d\d$", text("CHANGELOG.md")):
            print(version)
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
