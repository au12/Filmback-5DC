# Changelog

## v0.2.1 — 2026-12-24

**The first version that runs on a real 5D.** Earlier ones never started there: the camera worked as always, but trash did nothing. If you have one on your card, please update both `.BIN` files, or run the new `prepare-card.sh`.

### Fixed
- **Filmback starts.** Its own start-up code did the same as Magic Lantern's in the virtual 5D, but a real one didn't start it. Now it is Magic Lantern's code from 2012, byte for byte. No menus and no features of Magic Lantern's are in it.
- **One press on trash right after switching on no longer keeps Filmback out.** It takes three now. That was meant as a way out, and it caught whoever was quick.
- **`prepare-card.sh` says what is still missing.** It ended with "Done", but a 5D ignores the card until its start-up switch has been turned on once. The script says so now, with a link to the step.

### Added
- **A reminder before a long job.** From Canon, a 5D switches itself off after a minute, and a frame takes 18.5 seconds. So Filmback says how long it will take and where to change that, unless this camera has already stayed on for as many frames.
- **If Filmback can't start, it says why:** in `FILMBACK/START.TXT`, and with groups of blinks of the blue light.

### Changed
- **Filmback doesn't check for firmware 1.1.1 any more,** because the code that starts reliably doesn't. With other firmware the camera probably stays dark until you take the card out. Please look in Canon's menu before you install.
- **The step with the start-up switch is easier to get right.** There is a second place to get Magic Lantern's installer, a way to check that it is the right file, the commands for a Mac, and what each light means.
- **The log is saved after every frame,** so it is complete even if the camera falls asleep.

### Known from the first real camera
- Three frames, 18.5 seconds each. The prints are the same as the computer's, dot for dot.
- Not tried on a real 5D yet: a whole roll without a break, *Stay awake to develop*, and the start picture at switch-on.

## v0.2.0 — 2026-12-23

Filmback opens with a picture of its own now: the frame of film from its icon, on the camera's real screen. And it has developed its first raws from a real 5D, just as it should.

### Added
- **A start picture.** Half colored squares, half mountains, between two rows of sprocket holes. It shows for a second when you open Filmback for the first time after switching on, while Filmback looks through the card. Any button skips it.
- **The same when the camera starts,** if you want it: *Settings* → *Start picture* → *When the camera starts*. It is off at first for two reasons. The screen comes on without anybody having pressed a button, which nobody has tried on a 5D as far as we know. And a 5D starts anew each time it wakes up, so you will see it then, too. The shutter button ends it at once. If a start with it fails, the next one is a plain 5D, and after that the picture waits until you open Filmback.

### Changed
- **Raws from a real 5D are no longer guesswork.** Four of them came out as they should. Filmback reads every one of their 13 million samples as LibRaw does, and in the virtual 5D it develops them in 14 to 15 seconds each.
- **Canon's menu shouldn't shine through when Filmback opens.** It draws itself bit by bit underneath, so for the first moments Filmback's page goes over it again and again.

### Fixed
- **A button pressed right after trash could end up in Canon's menu.** That menu is open underneath, and for a tenth of a second, until Filmback's first screen was there, buttons still went to it. A quick press on SET could have changed one of Canon's settings unseen. Now none of them gets there.
- **A press on trash isn't lost any more when the camera ignored the one before,** because the shutter button was still half down for instance.

## v0.1.1 — 2026-12-23

Nothing new to see, but please use this version instead of 0.1.0. Before the first real 5D runs Filmback, everything it asks of the camera was compared once more with what Magic Lantern and Soup Engine have asked of real ones. In a few places Filmback went further than they did. It doesn't any more, or it has a way out.

### Fixed
- **The darkroom needs less from the camera.** It asked for a working space of 48 KB at the start, six times what any program has asked of a 5D before. Had the camera refused, nothing could have been developed. Now it is 8 KB, the size that Magic Lantern uses.
- **A print is whole, whatever the camera does with its thumbnail.** The thumbnail is written last, into the top of the finished file, and nobody knows if a 5D keeps the rest of a file then. Filmback now looks at the size afterwards. If it is wrong, it makes that print again without a thumbnail, and leaves thumbnails out from then on.
- **A slow card, or one with thousands of photos, no longer looks like a start that failed.** Filmback waited ten seconds. Now it waits for as long as the card is busy.
- **The start takes less for granted.** It works from wherever the camera puts the file, and it knows firmware 1.1.1 by two signs instead of one, so that a slip in the notes about the camera can't keep Filmback from starting.

## v0.1.0 — 2026-12-23

The first version to try. It has been tested in a virtual 5D from end to end and in a real one not yet, so please go through [the first-run list](docs/first-run.md) and say how it went.

### Added
- **Film rolls.** Load a film, choose 12, 24, 36 or 72 frames or no limit, push or pull it up to two stops, and shoot raw. When a roll is full the next one begins by itself. Nothing of Filmback runs while you take photos.
- **A darkroom in the camera.** *Develop* turns every waiting roll into full-size JPEGs, 4368 x 2912, straight from the raws. In the virtual 5D that takes 15 to 17 seconds a frame. You can take a photo in the middle of it.
- **Thirteen films:** eight for color, one for cinema nights, three in black and white, and one that is no film at all. Each is a text file on the card, and Soup Engine's recipes work as well.
- **Looking at prints, printing a roll again on another film, deleting prints.** The raws are never changed.
- **A start that looks after itself.** A damaged file, or a start that didn't finish, leads to a plain 5D. The version before stays on the card and takes over when a new one won't start. Trash, tapped while the camera starts, leaves Filmback out once.
- **A card script** for Mac and Linux that copies the files, marks the card and checks both.
- **A report** in one file, for when something is off, and a copy of the camera's ROM for whoever wants to help.
