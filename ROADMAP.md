# Roadmap

## Next

0.4.0 works well on a real 5D. Next: more rolls, and more cameras. Whether *Stay
awake to develop* works, whether developing by itself is welcome or in the way, and
what a real 5D does with *Large photos: All colors*. If that works, it can become
what everybody gets.

## Ideas

- **An example photo for each film** on the shelf, made beforehand and stored
  small, so that it shows what the film does and not only says it.
- **Films matched to real film:** the same scene on a roll and in a raw, one film
  after the other.
- **Format that keeps Filmback.** Empty the card without preparing it again.
- **The frame counter after each photo,** in the corner of Canon's review.
- **A card script for Windows,** so that EOScard isn't needed.
- **Faster still.** 0.4.0 got about 4 % out of it. The next step would be to
  arrange the engine for the real camera's cache, which is twice what it was made
  for.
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

- **v0.6.0** Fourteen new films, the chemistry of the real ones under the color
  films, and halation that only takes the red in a light.
- **v0.5.0** Photos over the whole screen, from a developed roll and from the
  contact sheet, which has larger frames.
- **v0.4.0** Develops a full roll by itself; a contact sheet to choose from; the
  date on the print; cartridges drawn after the real ones; the Film Lab develops
  whole rolls.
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
