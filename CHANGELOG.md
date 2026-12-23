# Changelog

## v0.1.0 — 2026-12-23

The first version to try. It has been tested in a virtual 5D from end to end
and in a real one not yet, so please go through
[the first-run list](docs/first-run.md) and say how it went.

### Added
- **Film rolls.** Load a film, choose 12, 24, 36 or 72 frames or no limit, push
  or pull it up to two stops, and shoot raw. When a roll is full the next one
  begins by itself. Nothing of Filmback runs while you take photos.
- **A darkroom in the camera.** *Develop* turns every waiting roll into
  full-size JPEGs, 4368 x 2912, straight from the raws. In the virtual 5D that
  takes 14 to 16.5 seconds a frame. You can take a photo in the middle of it.
- **Thirteen films:** eight for color, one for cinema nights, three in black and
  white, and one that is no film at all. Each is a text file
  on the card, and Soup Engine's recipes work as well.
- **Looking at prints, printing a roll again on another film, deleting prints.**
  The raws are never changed.
- **A start that looks after itself.** A damaged file, or a start that didn't
  finish, leads to a plain 5D. The version before stays on the card and takes
  over when a new one won't start. Trash, tapped while the camera starts,
  leaves Filmback out once.
- **A card script** for Mac and Linux that copies the files, marks the card and
  checks both.
- **A report** in one file, for when something is off, and a copy of the
  camera's ROM for whoever wants to help.
