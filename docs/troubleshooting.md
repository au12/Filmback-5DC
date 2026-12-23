# Troubleshooting

**First, always: take the card out.** Without it the camera is a plain 5D. If
that works, the camera is fine and the trouble is on the card. If the camera
doesn't react at all, take the battery out for ten seconds as well.

## Starting

**The camera stays dark with the card in, and starts without it.** The card is
marked, but there is no `AUTOEXEC.BIN` on it, or a damaged one. Run
`prepare-card.sh` again, or format the card in the camera.

**The camera starts, but trash does nothing.** One of these:

- The start before this one didn't finish, and Filmback stays away once to be
  safe. Switch off and on again.
- The card isn't marked. Formatting removes the mark. Prepare the card again.
- The start-up switch in the camera is off. Do
  [step 2](install.md#2-turn-the-cameras-start-up-switch-on-once) again.
- The camera doesn't have firmware 1.1.1.
- `FILMBACK/FILMBACK.BIN` is missing or damaged. Copy it again.
- Canon is showing something, a photo you just took for instance. While it
  does, all buttons are Canon's.

**The blue light blinked when I ran the installer.** The switch was on already
and is off now. Run it once more.

**An update made things worse.** Copy `FILMBACK/PREVIOUS.BIN` over
`FILMBACK/FILMBACK.BIN`. If the new version doesn't even start, Filmback does
that by itself at the third try.

## Shooting

**The frame counter stays at zero.** Canon's *Quality* must be RAW, or RAW +
JPEG. Filmback says so when it finds JPEGs only.

**The counter is behind.** It is worked out when you open Filmback and as
photos arrive on the card. A photo that is still being saved counts a moment
later.

**An `Err` on the display.** That is Canon's, with or without Filmback. Take
the battery out. If it only happens with the Filmback card, please report it.

## Developing

**The camera falls asleep.** Set *Auto power off* to *Off* in Canon's menu.
[More about that.](using.md#staying-awake)

**It stopped with "The card is full".** Make room and choose *Develop* again.
It goes on where it stopped.

**A frame is missing.** The end of the roll says how many had a fault, and the
report says which and why. A raw that was cut short, by a card pulled too early
for example, can't be developed.

**"Its film isn't on the card".** The recipe was deleted or renamed. Put it
back, or give the roll another film: *Rolls*, the roll, *Change its film*.

**The prints are too dark or too light.** They follow the exposure you chose,
as slide film would. *Even out brightness* in the settings corrects each
frame. Pushing or pulling changes the whole roll.

**Lamps make everything orange, or not.** That is the setting *White balance*:
the camera's or the film's.

## The screen

**Canon's menu flashes up before Filmback.** That is how it opens: it draws
over Canon's menu.

**Colors in Canon's menu look odd after Filmback closed.** They come back when
the screen has been off for a moment.

## Reporting a fault

1. Open Filmback, press INFO and choose *Save a report*. If you can, do it
   before switching off: the log lives in memory, and only the important moments
   go to the card.
2. Open an [issue](https://github.com/au12/Filmback-5DC/issues), say what you
   did and what you saw, and attach `FILMBACK/REPORT.TXT`. If the camera
   crashed, save the report after the next start: the log of the time before is
   in it.

The report has the versions, the settings, the rolls, what the camera's
processor and memory are like, and the log. No names, no serial number, no
pictures.

Please don't attach `ROM1.BIN`. It is Canon's, and can hold your name.
