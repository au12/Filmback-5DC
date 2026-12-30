# Development

## Building

On Linux, or a Mac with the same tools:

```sh
sudo apt install gcc make clang lld nodejs gcc-arm-none-eabi binutils-arm-none-eabi python3-numpy python3-pil zip
make                # the card: build/card
make test           # everything, about ten minutes
make zip            # what gets published
make site           # the Film Lab: build/site
```

`make host` builds two programs for the computer: `build/fbdev` develops a raw
with a film, and `build/vcam` is the virtual 5D.

## What is where

| | |
|---|---|
| `boot/` | The starter, `AUTOEXEC.BIN`, and where Canon's functions are. Meant to never change |
| `engine/` | Raw in, film print out. Knows nothing about cameras' insides |
| `engine/clean.c`, `glow.c`, `grain.c` | Hot pixels and specks of color; halation; the grain |
| `engine/stamp.c`, `contact.c` | The date in the corner; small pictures for the contact sheet |
| `engine/arm/` | The loops that matter, in assembly |
| `app/` | The main program: rolls, the darkroom, the card, the screens |
| `app/screens/` | One file a screen |
| `app/can.c`, `letters.c` | The cartridges, and their letters as outlines. `tools/mkletters.py` makes the letters |
| `app/view.c`, `layer.c` | A photo over the whole screen: in 16 colors of its own, or on Canon's photo layer |
| `app/marks.c` | Which frames are left out, lighter or darker: `FILMBACK/MARKS.DAT` |
| `films/` | The recipes, a copy of those in [au12/Filmback](https://github.com/au12/Filmback) |
| `web/` | The [Film Lab](https://au12.github.io/Filmback-5DC/): the page, and the engine built for the browser |
| `vcam/` | The virtual 5D |
| `tools/` | Sample raws, letters, icons and the start picture, packing, the pictures for these pages |
| `tests/` | |
| `install/` | The card script and the note that goes into the zip |

## Adding things

**A film:** in [au12/Filmback](https://github.com/au12/Filmback), for all cameras. `films/` here is a copy of
it. `python3 tools/films.py update` fetches the newest, `python3 tools/films.py test` says whether they are as
they came and look here as on the other cameras. Once a week a workflow does both and opens a pull request.
[The words of a recipe.](films.md#your-own)

**A setting:** a field in `settings` in `app/app.h` (take it from `spare`, so
that old state files still fit), a line in the table in
`app/screens/setup.c`, and the code that looks at it.

**A screen:** a file in `app/screens/` with `enter`, `draw` and `key`, and its
name in `app/app.h`. `ui_go(&it)` opens it. Everything is drawn on a page in
memory with the `d_...` functions; the page is 720 x 240, with dots 2.25 times
taller than wide.

**A key for recipes:** a field in `fb_film` in `engine/filmback.h`, a line in
`engine/film.c`, and the arithmetic in `film_color()` in `engine/bake.c`. If it
can go into the tables, it costs nothing per frame.

**Something that takes a while:** a `LAB_...` job in `app/lab.c`. It runs below
everything of Canon's.

**A label for the cartridges:** an entry in `labels[]` in `app/can.c`: up to four
bands of color and seven lines of words, with where they are around the cartridge.
`FB_LABELS` in `engine/filmback.h` counts them. The Film Lab draws the same list.
Draw it after the real cartridge, but with the letters that are there: please don't
copy a logo.

**The Film Lab** has no build tools and no packages: `web/build.sh` compiles
`engine/`, the shelf and the cartridges with clang and copies `web/page/`. Open it
with any web server on `build/site`. `lab.js` is the page, `engine.js` talks to the
engine, `worker.js` develops beside the page, and `roll.js` finds photos and packs
the zip. A new key for recipes needs a control in `lab.js` and its line in
`recipe.js`. The page goes out with each
release, and from *Actions* → *Film Lab* by hand after a change to `web/` alone.

**The start picture** is what the camera in `icon.svg` has on its screen. After
a change to the icon, `python3 tools/mklook.py FONTDIR` takes it out of there
and packs it into `app/look.c`, with 16 colors of its own.

Text that doesn't fit the screen is noted in the log, and a test looks for
that.

## Three rules

1. **Nothing is ever written to the camera.** No flash, no stored settings. The
   tests know the functions that could and fail if one turns up.
2. **When in doubt, plain Canon.** A missing file, a wrong checksum, a start
   that didn't finish: leave the camera alone.
3. **Raws are read, never written.** Every test compares them afterwards.

## The virtual 5D

`vcam/` runs the real files from the card. It is an ARM processor with caches,
memory and a cost for everything, and stand-ins for the parts of Canon's
firmware that Filmback uses. There is no Canon code in it.

```sh
build/vcam --card DIR < script
```

`DIR` is the memory card. A script is one command a line:

```
wait 2500
press trash
wait 700
screen home.png
shoot IMG_0001.CR2
battery
```

`vcam/main.c` lists them all. It can refuse writes, cut the power at the nth
access to the card, let the card be slow, and answer the way Canon's functions
might where nobody knows (`--odd`). Its menu can take its time (`--menu-ms`),
or hang the camera when nobody has pressed a button (`--menu-hangs`,
`--menu-sticks`), and it can be late to say that there is a new photo
(`--photo-ms`).

It is stricter than the real one. It stops the program at once when it writes
over itself, or to any memory that isn't its own and isn't on the short list of
Canon's in `may_write()`, reads or writes at an odd address, frees something
twice, or touches the camera's flash. A real camera would carry on, and nobody
would know.

It also stops the program when it asks for something that nobody has asked of a
real 5D: a stack above 8 KB, more stacks together than Magic Lantern's 2012
build has, a folder made where there is one already. When you use something of
Canon's in a new way, look first how others have used it, and put the limit in
there.

What it can't tell you is where it is wrong. It was built from other people's
notes, and its speed from Soup Engine's times on a real camera. When a real 5D
does something else, teach it to the virtual one first, then fix Filmback.

`make screens` takes the pictures in these pages again.

## The tests

| | |
|---|---|
| `install.py` | The card script marks a card's first sector and nothing else |
| `boot.py` | The start-up, step by step; which places in Canon's ROM the programs know |
| `starter.py` | Good, crashing, hanging, damaged main programs; the battery out at every moment |
| `../tools/films.py test` | The films are as they came from au12/Filmback, and look as on the other cameras: 192 colors each |
| `engine.py` | Assembly against C against the computer, dot for dot; gray, exposure; spots, stars, glow and grain; damaged files |
| `app.py` | Filmback used the way people use it. Every screen, every text |
| `full.py` | A full roll: the light, and the screen that comes up by itself |
| `sheet.py` | The contact sheet: frames left out, lighter, darker; and the date |
| `view.py` | Photos over the whole screen, from the prints and from the contact sheet; Canon's photo layer, with every answer it may give |
| `web.py` | The Film Lab prints the same as the camera, dot for dot; and, where playwright is installed, a browser that uses the page |
| `opening.py` | The start picture, buttons and photos in the middle of it, and a camera that doesn't take it well |
| `trouble.py` | The battery out, writes and reads refused, a monkey at the buttons |

`make test-long` tries every single moment instead of every twelfth, and two
thousand damaged files. It takes about an hour.

## Another camera

`engine/` is meant to move. For another Canon it needs the camera's raw layout
in `engine/cr2.c` and its color matrix, and nothing else, as long as the raw is
of the same kind and no wider than 4,400 dots. Wider ones need a longer
`FB_STRIDE`.

`boot/` and `vcam/` are about the first 5D only. `app/` is in between: most of
it would work anywhere that Magic Lantern does.

## Releases

A release is a commit on `main` whose `VERSION` has a section with a date in
`CHANGELOG.md`: `## v0.6.0 — 2026-12-30`. Without a date there, nothing is
published. The workflow runs the tests, builds the zip, looks into it, and makes
the tag and the release. It is the same in every repository of Filmback.

The zip is all that a card needs. `card/` in it goes on the card as it is, and
`card/FILMBACK/VERSION.TXT` says which camera and which version it is for, so that
other programs know it whatever the file is called. `tools/release.py` writes that
and checks the zip. It comes from [au12/Filmback](https://github.com/au12/Filmback),
like `tools/films.py`: change it there.
