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

> [!IMPORTANT]
> **This is a test version, and no real camera has run it yet.** It has been
> through several thousand starts in a [virtual 5D](docs/development.md#the-virtual-5d),
> with batteries pulled and cards refusing, and has developed raws from a real
> one there. If you put it in yours, please go through
> [the first-run list](docs/first-run.md) and say how it went.

## What it does

- **Rolls.** 12, 24, 36 or 72 frames, or no end. When one is full, the next
  begins by itself.
- **Nothing runs while you shoot.** Filmback works out afterwards which photo is
  on which roll, so there is nothing that could slow the camera down.
- **Full-size prints from the raw,** not from the camera's JPEG. White balance,
  highlights and shadows come from the sensor's own numbers.
- **Thirteen films,** from soft and creamy to coarse and black. Each is a small
  text file you can change. Soup Engine's recipes work too.
- **Push and pull,** grain, halation, black and white through a filter.
- **Print a roll again** on another film. The raws never change.
- **Its own screens,** large and plain, with a print appearing as it develops,
  and a frame of film to begin with.
- **Everything of Canon's is still there:** autofocus, metering, menus,
  playback. MENU on Filmback's first screen goes to Canon's.

[How to use it](docs/using.md) · [The films](docs/films.md)

![Six of the films: Honey 200, Mint 400, Alpine 50, then Postcard 64, Matinee 800, Newsprint 400](docs/films/sheet.jpg)
*Honey 200, Mint 400, Alpine 50. Postcard 64, Matinee 800, Newsprint 400.*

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
3. Once per camera, turn on its start-up switch with Magic Lantern's installer.
4. Switch on. The trash button opens Filmback.

[Each step in detail](docs/install.md) · [Getting rid of it](docs/install.md#getting-rid-of-it)

## Speed

In the virtual 5D, a full-size print takes 14 to 17 seconds and a roll of 36
9 to 10 minutes. A real one will probably need a third to a half more. Photos
come first at any time: half-press the shutter button and developing waits.

[How it works](docs/how-it-works.md)

## Limits

- Only the first EOS 5D, only firmware 1.1.1.
- It develops raws. With *Quality* on JPEG only there is nothing to develop.
- Canon's playback doesn't show the prints. Filmback does.
- Formatting a card in the camera removes Filmback from it.
- Set Canon's *Auto power off* to *Off* before you develop a roll, or the
  camera falls asleep in the middle and goes on later.

## The screens

| | |
|---|---|
| ![The start picture: a frame of film, half raw and half mountains](docs/screenshots/start.png) | ![A roll is done](docs/screenshots/developed.png) |
| ![The film shelf](docs/screenshots/shelf.png) | ![A new roll](docs/screenshots/load.png) |
| ![The rolls](docs/screenshots/rolls.png) | ![What you can do with a roll](docs/screenshots/roll.png) |
| ![Looking at the prints](docs/screenshots/prints.png) | ![The settings](docs/screenshots/settings.png) |

## More

| | |
|---|---|
| [Installing](docs/install.md) | the card, the switch, updating, getting rid of it |
| [Using it](docs/using.md) | buttons, rolls, developing, settings |
| [Films](docs/films.md) | all thirteen, and how to write your own |
| [Safety](docs/safety.md) | what it does to the camera, and what happens if |
| [The first-run list](docs/first-run.md) | for whoever tries it first |
| [Troubleshooting](docs/troubleshooting.md) | and reporting a fault |
| [How it works](docs/how-it-works.md) | rolls, the engine, speed |
| [The camera](docs/canon-5d.md) | what is known about Canon's side |
| [Development](docs/development.md) | building, tests, the virtual 5D, other cameras |
| [Roadmap](ROADMAP.md) · [Changelog](CHANGELOG.md) | |

## Thanks

Filmback has no Magic Lantern in it and runs without it, but it wouldn't exist
without what its people found out.

- [Magic Lantern](https://magiclantern.fm): how to start next to Canon's
  firmware, and nearly every address in it. Their installer turns the switch.
- [Soup Engine](https://github.com/jiijii0/soup-engine): film looks on a 5D.
  Its author found out how the camera's files really behave, and the recipe
  format is its own.
- [M-Film](https://github.com/HNGSeries/mfilm-canon-film-simulation): shoot
  first, develop the roll later.
- dcraw, LibRaw and ExifTool, for what is in a CR2.
- [Barlow](https://github.com/jpt/barlow), the letters on the screen, by Jeremy
  Tribby, under the SIL Open Font License.

## License

[GPL-2.0-or-later](LICENSE), like the projects it builds on. The letters in
`app/look.c` are made from Barlow and stay under the
[SIL Open Font License](docs/OFL.txt).

Canon and EOS are trademarks of Canon Inc., which has nothing to do with this
and doesn't support it. You use it at your own risk.
