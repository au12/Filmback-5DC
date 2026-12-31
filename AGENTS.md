# Working on Filmback for the EOS 5D

Read `docs/development.md` first: what is where, how to build, how to test.
How every Filmback looks, feels and works is in
[the standard](https://github.com/au12/Filmback/blob/main/docs/standard.md);
what is here wins for this camera.

**The goal:** the first EOS 5D as a film camera. Shoot raw at full speed,
develop whole rolls in the camera, at full size, fast. Speed and dependability
come before everything else. It has to be simple to use without a manual.

The app is called **Filmback**. This repository is `Filmback-5DC` because other
cameras may get one of their own, so keep `engine/` free of anything about the
5D's insides.

## Never

- **Never write to the camera:** no flash, no stored settings, no change of a
  property that isn't in `tests/proven.txt`. The start-up switch is Magic
  Lantern's installer's business. The risk of bricking has to stay essentially
  zero; that comes before any feature.
- **Never write to a raw,** and never replace or delete a file that Filmback
  didn't make.
- **Never call a function of Canon's that hasn't been called on a real 5D
  before,** unless it is behind a setting that is off, and says so. Add it to
  `tests/proven.txt` with who called it. The same goes for how it is called:
  no larger stack, no other order, no other moment. If nobody knows what the
  camera does, there has to be a way out for each answer, and a test for each.
- **Never commit Canon's code:** no ROM dump, no part of one, no firmware file.
  They can hold the owner's name and serial number too.
- **Never commit people's photos.** The ones in `docs/photos` and
  `web/photos` are free to use, and the README in each says why.
- **Only Magic Lantern's start-up code at run time,** the bytes in
  `boot/start.S`. Adam agreed to that on 2026-12-24, after a real 5D didn't
  start a rewrite of it. Nothing else of it. Knowledge from it is welcome, with
  credit. It is GPL, and so is this.
- **Never change those bytes or move them.** `tests/boot.py` checks. The virtual
  5D can't tell whether a real one would still start.
- **Never touch the starter, `boot/`, to make something quicker.** 0.3.0 did, and
  photos were lost on a real 5D. A test pins it to the one that is proven. The same
  goes for anything that runs before or while somebody takes pictures.
- **Never go over the screen more often than 0.2.1 did,** nor look at it all the
  time to catch Canon drawing. A flash of its menu does no harm; Adam said so.

## How it should stay

- Filmback opens over Canon's menu and never switches the screen itself.
- Canon's menu is really open underneath. No button but PLAY may reach Canon
  from the press that opens Filmback to the one that closes it.
- Trash has to be tapped three times during the start to leave Filmback out.
  Once was too easy to do by accident.
- The button and property hooks take a note and leave.
- Nothing runs while photos are taken. Developing stops when the screen closes.
- Assembly has a C version beside it that gives the same bits.
- Prints from the camera and from `fbdev` are the same, dot for dot.
- A setting takes its byte from `spare`, so that old state files still fit.
- Films have their real names, and their cartridges are honest replicas of the
  real ones, as a bow to them: their colors, their layout and what they say. Adam
  decided that for 0.4.0; the disclaimer in the README stays. The letters are our
  own (Barlow), never a copy of a logo or a scan of a label.
- **The films come from [au12/Filmback](https://github.com/au12/Filmback)** and are changed there, for all
  cameras at once. `films/` here is a copy, and `tools/films.py test` fails if somebody changed it. If a film
  looks wrong on this camera only, this camera is what gets fixed. The master of `tools/films.py` is there too.
- `.github/workflows/films.yml` looks for new films once a week, tests them and opens a pull request. It is the
  one workflow that runs by a clock, and the one thing that comes as a pull request. Adam wanted it so. It takes
  over recipes and colors, never a program, and merges nothing.
- The card script never replaces a film that somebody has changed. `films-known.txt` in the zip tells it which.
- The built-in Tri-X 400 is Adam's own recipe. Don't match it anew without asking.
- A print in a roll's folder is called `FB_0042.JPG`, on a second film `FB2_0042.JPG`: never like the camera's own
  JPEG. Beside its raw it has the raw's name, or Canon wouldn't know that they belong together. Adam asked for it.
- A film's file name has eight letters at most before the dot.
- The screen for a full roll never gets in the way of a photo: it waits until the
  camera has been left alone. `tests/full.py`.
- A full roll develops by itself after 20 seconds on that screen. On from the
  start, Adam wanted it so. Any button but SET stops it, a photo as well. Not with
  the contact sheet on, and not after being cut off twice.
- The contact sheet and the date are off from the start. A mark on a frame counts
  only while the contact sheet is on.
- Large photos bring 14 colors of their own; black and white stay for the line below.
  On the contact sheet, SET shows a frame large, and only there it leaves one out.
  12 on a page, Adam picked that.
- Canon's photo layer (`app/layer.c`) stays behind its setting, off from the start,
  until a real 5D has shown what it does. Adam wanted it so.
- The date is light on the film, before its colors and grain, never paint on top.
  Three kinds, no more.
- The Film Lab (`web/`) runs the camera's own engine and shelf. A print from it is
  the camera's, dot for dot. No packages, no build tools but clang, no uploads.
- The Film Lab opens with *Develop photos*: film, photos, prints, in that order.
  Knobs are behind *Make a film*. The cat stays the first sample.
- In the Film Lab, one film's finished print fades straight into the next one's.
  No look of its own in between: people compare films there.
- Hot pixels and color noise go before the film, grain comes last. Stars, the
  edges of colors and detail stay; noise in the brightness is left alone.
- Grain is random: no repeats, no seams, and every photo has its own. In the Film
  Lab it belongs to the print, not to the loupe.
- Glow is light, added before the film, in a ring, and only the red in a light
  glows. Its size and strength were set against real CineStill scans, by eye:
  no numbers were kept, so the tests hold it where it is. Adam likes this one, "way
  more natural" than the one up to 0.5.0: it goes into every release.
- `render_pieces` and `code_pieces` in `engine/develop.c` keep together what fits
  in the processor's cache. Measure with `armbench` after a change there.
- The recipes are CC BY-SA 4.0 (`films/LICENSE.md`), the rest is GPL.
- No Move up and Move down. Films are ordered by `ORDER.TXT`.
- Text on the screens, in the docs and in comments is short and plain, and says
  what it means for the person holding the camera.
- The icon is the back of a 5D in front of the scene on its screen. Adam picked
  it. Change `icon.svg`, then `rsvg-convert -w 512 -h 512 icon.svg -o icon.png`.
  No name or logo of Canon's on it.
- The start picture is what that 5D has on its screen; `tools/mklook.py` takes
  it from there. It shows when Filmback opens. When the camera is switched on,
  it only shows for whoever asked for it in the settings.

## Before a push

`make test`. It takes about ten minutes, less if you run its parts side by side,
and CI doesn't run on a push. After a
change to `boot/`, `app/card.c`, `app/state.c` or `app/lab.c`, also
`make test-long` before the next release. After a change to a screen or a film,
`make screens`. After a change to the Film Lab, look at it on a desk and on a phone:
`web/ui.cjs` tries both, and takes the pictures.

When a real 5D does something that the virtual one doesn't, teach the virtual
one first, then fix Filmback. Write it down in `docs/canon-5d.md`, with who saw
it.

## Releases

A commit on `main` that changes `VERSION` and adds a `## vX.Y.Z — YYYY-MM-DD`
section to `CHANGELOG.md`; without a date, nothing is published. CI tests, builds
the zip, checks it with `tools/release.py`, and makes the tag and the release.
Every release is a full one, never a prerelease, whatever its number: Adam's word, 2026-12-30.
1.0 is the first one that has done many rolls in real cameras.

In the changelog, keep each paragraph and each bullet on one line. GitHub shows
every line break in the notes of a release.

## Adam's to decide

- Whether *Stay awake to develop* should be on from the start, once a real 5D
  has shown that it works. The one in 0.2 didn't; 0.3 uses another property.
- Whether the start picture should show at every switch-on from the start. It
  works on his 5D. It shows at every wake-up then, too.
- Whether *Large photos* should be in all colors from the start, once a real 5D has
  shown that it works.
- What comes after the first real run: see `ROADMAP.md`.
