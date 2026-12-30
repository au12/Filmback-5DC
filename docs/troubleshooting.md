# Troubleshooting

**First, always: take the card out.** Without it the camera is a plain 5D. If
that works, the camera is fine and the trouble is on the card. If the camera
doesn't react at all, take the battery out for ten seconds as well.

## Starting

**The camera stays dark with the card in, and starts without it.** The card is
marked, but there is no `AUTOEXEC.BIN` on it, or a damaged one. Run
`prepare-card.sh` again, or format the card in the camera. It also happens with
other firmware than 1.1.1.

**The camera starts, but trash does nothing.** Look into the folder `FILMBACK`
on the card. Without a `STATE1.DAT` or `STATE2.DAT` in there, Filmback has never
started from this card. Then it is most likely the first of these:

- The start-up switch in the camera was never turned on. `prepare-card.sh` only
  sees to the card. Do
  [step 2](install.md#2-turn-the-cameras-start-up-switch-on-once), once. If you
  did, and the blue light blinked, the switch is off now. Do it once more.
- The start before this one didn't finish, and Filmback stays away once to be
  safe. Switch off and on again.
- The card isn't marked. Formatting removes the mark. Prepare the card again.
- The `AUTOEXEC.BIN` on the card is from 0.2.0 or before. Those didn't start on
  a real 5D. Run the `prepare-card.sh` of a newer version.
- You tapped trash three times or more while the camera was starting. That
  leaves Filmback out once. Switch off and on again.
- `FILMBACK/FILMBACK.BIN` is missing or damaged. Copy it again.
- Canon is showing something, a photo you just took for instance. While it
  does, all buttons are Canon's.

**The blue light blinks in groups after switching on.** Filmback says why it
didn't start: the number of blinks, three times over. It is in
`FILMBACK/START.TXT` as well, after *reason*.

| | |
|---|---|
| 2 | no memory |
| 3 | `FILMBACK.BIN` isn't there |
| 4 | `FILMBACK.BIN` is damaged. Copy it again |
| 5 | the card can't be written: full, or it refuses |
| 6 | the last start didn't finish. Switch off and on |
| 7 | trash was tapped three times. Switch off and on |
| 8 | the program didn't come up. The next start leaves it out |
| 9 | the buttons couldn't be hooked. Switch off and on |

**The blue light blinked when I ran the installer.** The switch was on already
and is off now. Run it once more.

**An update made things worse.** Copy `FILMBACK/PREVIOUS.BIN` over
`FILMBACK/FILMBACK.BIN`. If the new version doesn't even start, Filmback does
that by itself at the third try.

## Shooting

**`Err` on the display, or photos that aren't on the card.** Switch off, take the
battery out for ten seconds and use a card without Filmback until you know more.
If it was 0.3.0: don't use that version, it did this on a real 5D. After any crash,
save your photos, format the card in the camera and prepare it again: what was
being written then may have left the card's list of files damaged.

**The frame counter stays at zero.** Canon's *Quality* must be RAW, or RAW +
JPEG. Filmback says so when it finds JPEGs only.

**The counter is behind.** It is worked out when you open Filmback and as
photos arrive on the card. A photo that is still being saved counts a moment
later.

If it happens with 0.3.1 or later, please report it.

**The screen comes on by itself,** and the camera develops. The roll is full. Any
button but SET stops it, and so does taking a photo. *When a roll is full* in the
settings turns that off, or only the developing.

**A full roll waits and doesn't develop by itself.** The contact sheet is on: then
it waits for you. Or developing was cut off twice, by an empty battery or because
the camera fell asleep. Develop a roll yourself, and it starts by itself again.

## Developing

**The camera falls asleep.** Switch on *Stay awake to develop* in Filmback's
settings. If it still does, set *Auto power off* to *Off* in Canon's menu.
[More about that.](using.md#staying-awake)

**It stopped with "The card is full".** Make room and choose *Develop* again.
It goes on where it stopped.

**A frame is missing.** The end of the roll says how many had a fault, and the
report says which and why. A raw that was cut short, by a card pulled too early
for example, can't be developed.

**"Its film isn't on the card".** The recipe was deleted or renamed. Put it
back, or give the roll another film: *Prints*, the roll, *Change its film*.

**The prints are too dark or too light.** They follow the exposure you chose,
as slide film would. *Even out brightness* in the settings corrects each
frame. Pushing or pulling changes the whole roll.

**Lamps make everything orange, or not.** That is the setting *White balance*:
the camera's or the film's.

**My roll's film has another name now.** Before 0.3 the films had names of their
own. Rolls that were on Honey 200 are on Gold 200, Linen on Portra 400, and so
on. Prints that are done stay as they are.

## The screen

**Canon's menu flashes up before Filmback, or for a moment while it is open.**
Canon's menu is really there, and Filmback draws over it. When Canon draws
something again, it can show for a blink. It does no harm.

**Colors in Canon's menu look odd after Filmback closed.** They come back when
the screen has been off for a moment.

## Reporting a fault

1. Open Filmback, press INFO and choose *Write a report*. If you can, do it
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
