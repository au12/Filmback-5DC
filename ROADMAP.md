# Roadmap

## Next

Whole rolls on a real 5D. It has started and developed its first frames. The [first-run list](docs/first-run.md) asks for it,
and the report writes most of it down: how much memory is free, whether *Stay awake to develop* works, and whether the start
picture may show by itself when the camera starts.

## Ideas

- **Your last photo on every film.** The shelf shows what each film is like in
  words; it could show the last frame, small, on the film you are looking at.
- **A contact sheet** as the first print of a roll.
- **One frame lighter or darker,** or left out, before a roll is developed.
- **Clean up hot pixels.** The sensors are twenty years old.
- **Format that keeps Filmback.** Empty the card without preparing it again.
- **The frame counter after each photo,** in the corner of Canon's review.
- **A card script for Windows,** so that EOScard isn't needed.
- **A page that makes films,** with sliders and the camera's own engine in the
  browser.
- **Other cameras,** each in a repository of its own around the same
  [engine](docs/development.md#another-camera). The 5DS R first, if a copy of
  its ROM can be had.

## Deferred

- **An installer of its own for the start-up switch.** It would be new code in
  the one place where a mistake can't be undone, and Magic Lantern's works.
  Revisit if theirs becomes impossible to get.
- **Camera settings on Filmback's screens** (ISO, quality, metering). Changing
  them writes to Canon's settings memory, which Filmback doesn't do. Revisit
  after it has run on real cameras for a while, one setting at a time.
- **Prints in Canon's own playback.** Canon looks only into folders named like
  its own, and such folders change how it numbers your photos. *Prints go:
  Beside the raws* is the way until somebody finds a better one.
- **Developing while you shoot.** It would take time and card access from the
  camera at the worst moment. Rolls are the answer to that.

## Shipped

- **v0.2.1** Starts on a real 5D, with Magic Lantern's own start-up code.
- **v0.2.0** A start picture, and the first raws from a real 5D developed as
  they should be.
- **v0.1.1** Asks nothing of the camera that hasn't been asked of a real 5D
  before, or has a way out.
- **v0.1.0** Rolls, the darkroom, thirteen films, a start that looks after
  itself, the virtual 5D.
