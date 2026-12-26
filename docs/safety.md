# What can go wrong, and what then

The short version: Filmback never writes to Canon's firmware and never writes
to the camera's settings memory. Take the card out and you have the 5D you
always had. What is left is the one start-up switch, and that has been turned
on and off on this camera since 2012.

**It works on a real 5D,** since December 24, 2026: 0.2.1, 0.3.1 and now 0.4.0.
Only 0.3.0 didn't. It crashed, and photos taken with it never reached the card, so
don't use that one; every version since starts the way 0.2.1 did. Each version
also goes through several thousand starts in a
[virtual 5D](development.md#the-virtual-5d) first, with batteries pulled and cards
refusing. So far it is one real camera, though. If yours does something else, please
[say so](https://github.com/au12/Filmback-5DC/issues).

## What it does to the camera

| | |
|---|---|
| Canon's firmware | Never written. Filmback doesn't know a function that could. |
| Canon's settings memory | Never written. Filmback's own settings are a file on the card. |
| The start-up switch | Not touched by Filmback. Magic Lantern's installer turns it on once, when you ask it to. |
| Your raws | Opened for reading only. |
| The camera's own JPEGs | Never replaced, never deleted. |
| Everything else | Lives in memory, and is gone when you switch off. |

Everything Filmback asks of Canon's firmware, other programs have asked of real
5Ds before, with two exceptions that are off until you turn them on. *Stay awake to
develop* asks the camera to leave auto power off alone for a while. Canon's own
firmware asks the same around erasing a photo. It is a message, not a setting:
nothing of it is stored, and it is over when the camera is switched off. *Large
photos: All colors* asks Canon's firmware to show a photo of Filmback's where its own
playback shows yours, with the same two calls. Nothing of that is stored either, and
if the camera doesn't come back from it, the setting is off at the next start.

The screen that says a roll is full, and *Start picture: When the camera starts*,
open Canon's menu without anybody having pressed a button. A real 5D has done
that for the start picture, and nothing came of it.

A bricked camera is one whose own firmware is damaged. For that, something has
to write to it. The only programs in this story that write to the camera at
all are Canon's updater and Magic Lantern's installer, and the second flips
one switch.

## The one real risk

Step 2 of [installing](install.md#2-turn-the-cameras-start-up-switch-on-once),
the start-up switch. It writes to the camera's flash memory, for a moment, in
the place that Canon made for this switch. That is why the instructions want a
full battery and no grip. You need it once in the camera's life, and not at
all if Magic Lantern or Soup Engine already starts.

Filmback has no installer of its own, on purpose. It would be new code in the
one place where a mistake can't be undone. Magic Lantern's has been used on
this camera for fourteen years. It looks for the right code in the camera first,
and if that isn't there, or if it reads the switch wrongly, it stops before it
writes.

## What happens if ...

| If | then |
|---|---|
| the card is taken out | the camera starts as a plain 5D |
| another card is in | a plain 5D |
| `FILMBACK.BIN` is missing | a plain 5D |
| `FILMBACK.BIN` is damaged | it is checked before it runs. The previous version starts, or a plain 5D |
| Filmback crashes while starting | take the battery out. The next start is a plain 5D by itself; the one after that uses the previous version, if there is one |
| a new version doesn't start | the same: the third time you switch on, the old one is back |
| it misbehaves later on | battery out. Tap the trash button three times while it starts to leave it out once, or use another card |
| the camera doesn't take the start picture well, if you asked for it at every start | battery out. The next start is a plain 5D. After that the picture waits until you open Filmback |
| its screens hang | after six seconds the buttons are Canon's again |
| something writes over Filmback in memory | it notices before it opens or develops, and gives the buttons back to Canon until the next start |
| the camera has other firmware than 1.1.1 | it probably stays dark with that card. Take the card out, and the battery for ten seconds, and it starts. Nothing in the camera is changed |
| the battery dies while a roll develops | that one frame is done again. The others are safe, and so are the raws |
| the battery dies while it saves its own state | there are two copies, written in turn |
| the card is full | developing stops and says so. No half print is left |
| a raw is damaged | it is left out and counted; the others are developed |
| you press the shutter button while it develops | the camera takes the photo. Developing waits |
| the card is formatted in the camera | Filmback is gone from it. The camera is a plain 5D with that card |
| `AUTOEXEC.BIN` is deleted or damaged but the card is still marked | the camera stays dark with that card. Take it out, and the battery for ten seconds, and it starts |

The last one isn't a fault of Filmback's but how Canon's switch works. It
looks worse than it is.

## How the start works

1. Canon's start-up code finds the switch on and the card marked. It loads
   `AUTOEXEC.BIN`, the *starter*.
2. The starter starts Canon's firmware the way Canon does, with half a megabyte
   of memory set aside. The code for this is Magic Lantern's, from its build of
   2012, byte for byte. It has started 5Ds all these years. A test makes sure
   that not one byte of it changes.
3. That code is made for firmware 1.1.1 and doesn't check for it, so please do
   before you install.
4. When the camera is up, it reads `FILMBACK.BIN` and checks it. It writes down
   on the card that a start has begun (`START.DAT`), starts the program, and
   removes the note once the program reports that all is well.
5. If that note is still there at the next start, the last one failed, and the
   program is left alone.

Versions that have started well twice are kept as `PREVIOUS.BIN`.

Nothing checks the starter before it runs, so it is small, `prepare-card.sh`
compares it after copying, and it changes as rarely as possible.

## What the tests look at

Every one of them checks that nothing kept in the camera was written, that no
raw changed, and that Filmback wrote only to memory of its own and to the few
places of Canon's that it has to touch: the picture on the screen, its
colors, the two lights and the hooks for the buttons. Beyond that:

- the start-up, step by step, against Magic Lantern's 2012 build
- which places in Canon's firmware the two programs know. Each of the 38
  functions that Filmback calls has been called on real 5Ds before: 35 by
  Magic Lantern's 2012 build, 3 by Soup Engine. The
  [list](../tests/proven.txt) is part of the test. Anything that isn't on it
  fails, and so does anything that has to do with the start-up switch.
- starts that crash, hang, or are cut off, at every moment
- the battery pulled at every single step of developing a roll, and every read
  and write refused once. In the end the roll has to be whole.
- a camera that hangs when its screen comes on by itself, a menu that never
  closes again, and photos from the first moment on
- somebody who presses every button at random, takes photos and pulls the
  battery
- two thousand damaged raws, under a memory checker

What remains is in [the first-run list](first-run.md): the things only a real
5D can answer.
