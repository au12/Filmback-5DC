# Roadmap

## Next

0.3.2 on a real 5D, for several rolls without a crash. Nothing new on the camera's side before that. Then whether *Stay awake
to develop* works, and whether the screen for a full roll is welcome.

Then the films, against real ones: the same scene on a roll and in a raw.

## Ideas

- **Your last photo on every film.** The shelf shows what each film is like in
  words; it could show the last frame, small, on the film you are looking at.
- **A contact sheet** as the first print of a roll.
- **One frame lighter or darker,** or left out, before a roll is developed.
- **Format that keeps Filmback.** Empty the card without preparing it again.
- **The frame counter after each photo,** in the corner of Canon's review.
- **A card script for Windows,** so that EOScard isn't needed.
- **Faster developing.** The real camera has twice the cache that the engine was
  arranged for.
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

- **v0.3.2** Grain and halation as on real film; hot pixels and specks of color
  taken out; the Film Lab's loupe shows the print itself.
- **v0.3.1** Back to the start of 0.2.1, after crashes and lost photos with 0.3.0.
- **v0.3.0** Twenty films by their real names, matched anew; cartridges; a screen
  for a full roll; the Film Lab; a new way to stay awake.
- **v0.2.1** Starts on a real 5D, with Magic Lantern's own start-up code.
- **v0.2.0** A start picture, and the first raws from a real 5D developed as
  they should be.
- **v0.1.1** Asks nothing of the camera that hasn't been asked of a real 5D
  before, or has a way out.
- **v0.1.0** Rolls, the darkroom, thirteen films, a start that looks after
  itself, the virtual 5D.
