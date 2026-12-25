# Using Filmback

Load a film. Take photos. Develop the roll. That's all there is to it; the
rest of this page is detail.

## Buttons

| Button | While taking photos | In Filmback |
|---|---|---|
| Trash | opens Filmback | closes it |
| MENU | opens Filmback too (can be changed) | one step back; from the first screen, Canon's menu |
| Either dial, joystick | Canon's | choose |
| SET | Canon's | do it |
| INFO | Canon's | help |
| PLAY | Canon's playback | Canon's playback |
| Shutter, half pressed | | closes Filmback: the camera is ready at once |

Whenever Canon shows something itself, such as playback, its menu or the photo
you just took, all buttons are Canon's. So trash still erases in playback.

## Load a film

*Film* opens the shelf. Turn the dial through the cartridges and press SET. Then
choose:

- **Length:** 12, 24, 36 or 72 frames, or no limit.
- **Push or pull:** the whole roll lighter or darker, up to two stops either
  way, in thirds.
- **Starts with:** only there if the card holds raws that are on no roll yet.
  They can go on this one.

Choosing *Film* while a roll is in the camera changes that roll's film. The
photos don't mind: they are raws, and no film has touched them yet.

## Shoot

Set Canon's *Quality* to RAW (or RAW + JPEG) and take photos as always.
**Nothing of Filmback runs while you do.** It works out later which photos
belong to which roll, from the files on the card.

When a roll is full, a new one with the same film begins by itself. Nothing is
ever refused, and no frame is lost at the end of a roll.

**Then put the camera down, and it develops by itself.** The blue light blinks a
few times, and [a screen](screenshots/full.png) says that the roll is full. It
comes up once the camera has been left alone for eight seconds and the card's
light is out, never over a photo that you are looking at or while your finger is
on the shutter button. After 20 seconds more it begins to develop.

- **Not now?** Any button stops it, and so does the shutter button. The roll waits
  under *Develop*. SET starts at once.
- **Taking photos comes first,** as always. Half-press at any time.
- **In a bag** it would light up and use the battery: a roll of 36 is about 11
  minutes of work. If you put your camera away at once, switch it off, or set
  *When a roll is full* to *Light and screen*, *Light only* or *Nothing*.
- **It needs a camera that stays on.** See [staying awake](#staying-awake). If it
  gets cut off twice, it stops trying by itself until you have developed a roll
  yourself.

If you missed the screen, because the camera fell asleep for example, it is the
first thing you see when you open Filmback.

This is new in 0.4.0 and has only run in the virtual 5D so far.

If the camera saves JPEG only, the first screen says so. There is nothing to
develop in a JPEG.

## Develop

*Develop* takes the film out and develops it, along with every other roll that
waits. Prints appear one after the other under the safelight.

- **Switch on *Stay awake to develop*, or set Canon's *Auto power off* to
  *Off***, or the camera falls asleep in the middle. Filmback [reminds you](screenshots/before.png) before a job
  that is longer than any this camera has stayed on for. Nothing is lost if it
  falls asleep: *Develop* goes on where it was.
  See [staying awake](#staying-awake).
- **Half-press the shutter button at any time to take a photo.** Developing
  waits in the middle of the frame and goes on when you open Filmback again.
- SET stops it, after asking. Finished prints stay; Develop goes on later where it stopped.
- If the battery runs out, you lose the frame it was working on and nothing
  else.

How long it takes is in [How it works](how-it-works.md#speed).

### The contact sheet

Set *Before developing* to *Contact sheet*, and *Develop* begins with
[all frames of the roll](screenshots/contact.png), small, on their film.

| | |
|---|---|
| Either dial, or the joystick left and right | the next frame. 24 are on a page |
| Joystick up and down | lighter and darker, in thirds of a stop, up to two stops |
| SET | leaves the frame out, or takes it back in |
| INFO | jumps to the button |
| The button | the next roll, or *Develop* |

A frame that is left out gets no print. Its raw stays, and you can take it back in
later and develop the roll again. The marks are kept on the card, and count only
while the contact sheet is on. With it on, a full roll doesn't develop by itself:
it waits for you.

### The date on the print

*Date on the print* burns the day into the corner, as the date back of a film
camera did: orange light on the film, part of the picture from then on.

| | |
|---|---|
| *Orange* | '26 12 24, seven strokes, leaning a little, as on most compact cameras |
| *Amber* | 12 24 '26, upright |
| *Red dots* | 26.12.24, small dots |

It is the day the raw was taken, by the camera's clock. On black and white film it
is white, and on a bright sky you hardly see it, as it was.

### Staying awake

A camera that nobody touches switches itself off, after a minute as it comes
from Canon, and developing a roll takes longer than that. There are two ways
around it:

- *Auto power off* → *Off* in Canon's menu. This always works, and the camera
  then stays on all day if you forget it.
- *Stay awake to develop* in Filmback's settings. Only while it develops, it asks
  the camera to leave auto power off alone, the way Canon's own firmware does
  while it erases photos. Afterwards everything is as you set it. This is new in
  0.3 and hasn't been tried on a real 5D yet, so it is off until you turn it on.
  The one in 0.2 didn't work: it used a message of later Canons that the 5D
  doesn't know. If you try it, please
  [say what happened](https://github.com/au12/Filmback-5DC/issues).

## Where the prints are

In `DCIM/ROLL0001`, `DCIM/ROLL0002` and so on, with the same numbers as the
raws: `IMG_0042.CR2` becomes `IMG_0042.JPG`. They are ordinary JPEGs, 4368 x
2912, with the shooting data in them, and the film, roll and frame in the
description.

Canon's playback doesn't look into those folders. Look at the prints in *Rolls*
→ *Look at the prints* instead. Or set *Prints go* to *Beside the raws*, if you
want them where the camera's own JPEGs would be. A JPEG that the camera made
is never replaced.

## Rolls

*Rolls* lists them all, the newest first. SET on one:

- **Look at the prints**
- **Print it again on another film.** This makes a second roll out of the same
  photos. The first one's prints stay.
- **Delete its prints.** It asks first. The raws stay, always.
- **Change its film**, **Take it out** (without developing it now)

## Settings

| Setting | |
|---|---|
| Prints | *Finest*, 2 to 4 MB each, or *Smaller files*, a third less. Hard to tell apart |
| White balance | *The camera's*: as the camera was set. *The film's*: daylight film under a lamp turns orange, as it used to |
| Even out brightness | Lifts dark photos and calms bright ones, frame by frame, the way a photo lab would. Off: every frame as exposed |
| Grain, Glow around lights | Without them, if you like the colors but not that |
| Date on the print | Off, or one of [three kinds](#the-date-on-the-print) |
| Prints go | In a folder for each roll, or beside the raws |
| When a roll is full | *Develop it* by itself; *Nothing*; *Light only*; *Light and screen* |
| Before developing | Nothing, or [the contact sheet](#the-contact-sheet) |
| Stay awake to develop | See [above](#staying-awake) |
| MENU opens | Filmback, or Canon's menu as before |
| Start picture | See [below](#the-start-picture) |
| Detailed log | For finding faults |
| Help and faults | How it works, a report, a copy of the camera's ROM |

Each setting is saved as you change it. They live on the card, not in the
camera.

### The start picture

The first time you open Filmback after switching on, a frame of film shows for
a second, the one from its icon. Filmback looks through the card meanwhile. Any
button skips it.

*Start picture* in the settings has two more choices:

- *When the camera starts.* The screen lights up by itself for a moment and
  goes dark again. For a 5D, waking up is a start as well, so it shows then,
  too. Any button ends it, and so does the shutter button. Opening the screen
  without a press on a button is new on this camera, so try it before you rely
  on it. If a start with it fails, the next one is a plain 5D, and after that
  the picture waits until you open Filmback.
- *Off.*

## Leaving Filmback out

- **Once:** tap the trash button three times right after switching on.
- **With another card:** any card without Filmback starts a plain 5D.
- **For good:** [Getting rid of it](install.md#getting-rid-of-it).
