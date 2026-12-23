# Changelog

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
