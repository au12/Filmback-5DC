<p align="center"><img src="icon.png" width="132" alt=""></p>

<h1 align="center">Filmback for the EOS 5D</h1>

<p align="center">
Turns the first Canon EOS 5D into a film camera.<br>
Load a film, shoot raw at full speed, develop the whole roll in the camera.<br>
Every print is a full-size JPEG, 4368 x 2912, made from the raw.
</p>

<p align="center">
<img src="docs/screenshots/home.png" width="49%" alt="The first screen: the loaded film, the frames taken and left, and what you can do">
<img src="docs/screenshots/darkroom.png" width="49%" alt="The darkroom: a print appearing under the safelight">
</p>

**Version 0.4.0 works great on a real 5D.** It never writes to Canon's firmware or
settings: take the card out and you have the 5D you always had. Filmback is young,
so if something looks odd on yours, [say so](https://github.com/au12/Filmback-5DC/issues).
**[Install it](#install)**

## What it does

- **Rolls.** 12, 24, 36 or 72 frames, or no end. When one is full, the next
  begins by itself.
- **Develops by itself.** Put the camera down when a roll is full, and
  [it starts](docs/screenshots/full.png). Any button stops it, and a setting
  turns it off.
- **[A contact sheet](docs/screenshots/contact.png),** if you like: every frame on
  its film. SET shows one [over the whole screen](docs/screenshots/large.png), where
  you make it lighter or darker, or leave it out. Then develop.
- **Look at your prints** in the camera, [as large as the screen](docs/screenshots/prints.png).
- **The date in the corner,** burned in like a film camera's date back did it.
  Three kinds; off at first.
- **Nothing runs while you shoot.** Filmback works out afterwards which photo is
  on which roll, so there is nothing that could slow the camera down.
- **Full-size prints from the raw,** not from the camera's JPEG. White balance,
  highlights and shadows come from the sensor's own numbers.
- **34 films by their real names,** from Portra 400 and Gold 200 to
  CineStill 800T, Kodachrome 64 and Tri-X 400, each matched to
  [what is known of it](docs/films.md#how-close-are-they).
- **Cartridges on the shelf** that turn as you go through them, drawn after the
  real ones. Most of those films aren't made any more; this is a bow to them.
- **[Film Lab](https://au12.github.io/Filmback/):** a web page that develops
  single photos and whole rolls with the camera's own engine, and where you make
  films of your own.
- **Grain and halation as on film:** random specks, never the same twice, and
  red rings round lamps on CineStill. Hot pixels and specks of color are
  [taken out first](docs/how-it-works.md#cleaning-up).
- **Push and pull,** and black and white through a filter.
- **Print a roll again** on another film. The raws never change.
- **Its own screens,** large and plain, with a print appearing as it develops,
  and a frame of film to begin with.
- **Everything of Canon's is still there:** autofocus, metering, menus,
  playback. MENU on Filmback's first screen goes to Canon's.

[How to use it](docs/using.md) · [The films](docs/films.md)

![Six of the films: Portra 400, Gold 200, Velvia 50, then Kodachrome 64, CineStill 800T, Tri-X 400](docs/films/sheet.jpg)
*Portra 400, Gold 200, Velvia 50. Kodachrome 64, CineStill 800T, Tri-X 400.*

## Film Lab

<p align="center">
<img src="docs/screenshots/lab-desktop.jpg" width="76%" alt="The Film Lab: a shelf of cartridges, a photo of an owl on Portra 400, the contact sheet of the roll below, and what the prints should be like">
<img src="docs/screenshots/lab-phone.jpg" width="21.5%" alt="The same on a phone">
</p>

**[au12.github.io/Filmback](https://au12.github.io/Filmback/)** Choose a
film, drop your photos or the whole card on the page, and take the prints. A raw
from a 5D gets the camera's own print, dot for dot, in about half a second; a roll
of 36 takes ten on a quick computer. JPEGs from any camera work, too.
*Make a film* has curves, colors, grain, glow and the cartridge: save the film,
copy it to `FILMBACK/FILMS`, done. Your photos stay on your computer; nothing is
uploaded. [More about it](docs/film-lab.md)

## Safe by design

- **Canon's firmware is never written to,** and neither is the camera's memory
  for settings. Filmback lives on the card.
- **Take the card out and it is a plain 5D.**
- A damaged or missing file starts a plain 5D. So does the start after a crash,
  by itself. The previous version stays on the card and takes over if a new one
  won't start.
- One switch in the camera has to be turned on, once. Canon built it in, and
  Magic Lantern's installer has been turning it on since 2012.
- Every function of Canon's that Filmback calls has been called on real 5Ds
  before. [The list](tests/proven.txt) is part of the tests.

[What can go wrong, and what then](docs/safety.md)

## Install

You need the first 5D, from 2005, with firmware 1.1.1.

1. Download the zip from the
   [releases](https://github.com/au12/Filmback-5DC/releases).
2. `sh prepare-card.sh /Volumes/EOS_DIGITAL` puts it on a memory card. On
   Windows, copy the files and use EOScard.
3. Once per camera, turn on its start-up switch with Magic Lantern's installer,
   which is in the zip, too.
4. Switch on. The trash button opens Filmback.

[Each step in detail](docs/install.md) · [Getting rid of it](docs/install.md#getting-rid-of-it)

## Speed

A full-size print takes about 19 seconds on a real 5D: about 4 minutes for a
roll of 12 and 11 for 36. Photos come first at any time: half-press the shutter
button and developing waits.

[How it works](docs/how-it-works.md)

## Limits

- Only the first EOS 5D, only firmware 1.1.1.
- It develops raws. With *Quality* on JPEG only there is nothing to develop.
- Canon's playback doesn't show the prints. Filmback does.
- Formatting a card in the camera removes Filmback from it.
- Switch on *Stay awake to develop* before you develop a roll, or set Canon's *Auto
  power off* to *Off*. Otherwise the camera falls asleep in the middle and goes on
  later.
- The films are as close as tables and scans can bring them. Nobody has compared
  them with a real roll of the same scene.

## The screens

| | |
|---|---|
| ![The start picture: a frame of film, half raw and half mountains](docs/screenshots/start.png) | ![A roll is done](docs/screenshots/developed.png) |
| ![The roll is full, and develops in 17 seconds](docs/screenshots/full.png) | ![The contact sheet: one frame left out, two made lighter](docs/screenshots/contact.png) |
| ![Before a long job: will the camera stay on?](docs/screenshots/before.png) | ![The film shelf, in black and white](docs/screenshots/shelf-bw.png) |
| ![The film shelf](docs/screenshots/shelf.png) | ![A new roll](docs/screenshots/load.png) |
| ![The rolls](docs/screenshots/rolls.png) | ![What you can do with a roll](docs/screenshots/roll.png) |
| ![Looking at the prints, over the whole screen](docs/screenshots/prints.png) | ![A frame of the contact sheet, large and a little lighter](docs/screenshots/large.png) |
| ![The settings](docs/screenshots/settings.png) | |

## More

| | |
|---|---|
| [Installing](docs/install.md) | the card, the switch, updating, getting rid of it |
| [Using it](docs/using.md) | buttons, rolls, developing, settings |
| [Films](docs/films.md) | all 34, how they were matched, and how to make your own |
| [Film Lab](docs/film-lab.md) | single photos, whole rolls and films of your own, on a web page |
| [Safety](docs/safety.md) | what it does to the camera, and what happens if |
| [The first-run list](docs/first-run.md) | a tour of everything, to try it all once |
| [Troubleshooting](docs/troubleshooting.md) | and reporting a fault |
| [How it works](docs/how-it-works.md) | rolls, the engine, speed |
| [The camera](docs/canon-5d.md) | what is known about Canon's side |
| [Development](docs/development.md) | building, tests, the virtual 5D, other cameras |
| [Roadmap](ROADMAP.md) · [Changelog](CHANGELOG.md) | |

Filmback is there for [other cameras](https://github.com/au12/Filmback#readme) too, with the
same films and the same idea of a roll.

## Thanks

Filmback runs without Magic Lantern. Only the few bytes that start it are theirs.
But it wouldn't exist without what its people found out.

- [Magic Lantern](https://magiclantern.fm): how to start next to Canon's
  firmware, and nearly every address in it. Their installer turns the switch, and comes along
  as they made it (GPL).
- [Soup Engine](https://github.com/jiijii0/soup-engine): film looks on a 5D.
  Its author found out how the camera's files really behave, and the recipe
  format is its own.
- [M-Film](https://github.com/HNGSeries/mfilm-canon-film-simulation): shoot
  first, develop the roll later, and cartridges that look like the real ones.
- The [RawTherapee Film Simulation Collection](https://rawpedia.rawtherapee.com/Film_Simulation)
  by Pat David, Pavlov Dmitry and Michael Ezra: how each film turns its colors.
- [spektrafilm](https://github.com/andreavolpato/spektrafilm) by Andrea Volpato and
  [Film Lab](https://github.com/risan/filmlab) by risan, for reading the makers' data sheets: what each
  layer of a film sees.
- [Soup Stocks](https://jiijii0.github.io/soup-stocks/), the first page to make
  films for a 5D.
- dcraw, LibRaw and ExifTool, for what is in a CR2.
- [Barlow](https://github.com/jpt/barlow), the letters on the screen, by Jeremy
  Tribby, under the SIL Open Font License.

## License

[GPL-2.0-or-later](LICENSE), like the projects it builds on. The letters in
`app/look.c` and `app/letters.c` are made from Barlow and stay under the
[SIL Open Font License](docs/OFL.txt). The film recipes in `films/` are under
[CC BY-SA 4.0](films/LICENSE.md).

Canon and EOS are trademarks of Canon Inc. The names of the films and their
makers belong to their owners, and so does the look of the real cartridges, which
the ones here are a bow to. None of them has anything to do with this or supports
it. You use it at your own risk.
