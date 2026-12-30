# Installing

Filmback lives on the memory card. Canon's firmware stays in the camera,
untouched, and does what it always did. Two things are needed for the camera
to start Filmback from a card:

- **a start-up switch in the camera**, which you turn on once. Canon built it
  in; it is off when a camera leaves the shop. [Magic Lantern](https://magiclantern.fm)'s
  installer for the 5D turns it on, and off again.
- **a mark on the card**, two words in its first sector that say "you may
  start from me". Every card that should start Filmback needs it.

Without the mark, a card is an ordinary card and the camera an ordinary 5D.
[What can go wrong, and what then](safety.md) has the details.

## What you need

- The first EOS 5D, from 2005. No other camera, not a 5D Mark II either.
- **Firmware 1.1.1.** With the mode dial on P, press MENU and look for
  *Firmware Ver.* in the yellow tabs. If yours is older, it has to be updated
  first, with a card of 2 GB or less: older versions may not read a larger one.
  Canon has taken the file off its site; in
  [this thread on Canon's own forum](https://community.usa.canon.com/t5/Camera-Software/Looking-for-latest-firmware-for-Canon-EOS-5D-Classic-MkI/m-p/365598)
  people compare the copies that are still around. On any other version
  Filmback notices, and leaves the camera alone.
- A CompactFlash card and a card reader.
- For step 2, a full battery, and no battery grip.

If Magic Lantern or Soup Engine already starts on your 5D, the switch is on.
Do step 1 and leave out step 2.

## 1. Prepare a card

Format the card in the camera. That erases everything on it. Then download
the zip from the [newest release](https://github.com/au12/Filmback-5DC/releases)
and unzip it.

**On a Mac or on Linux**, open a terminal in the unzipped folder:

```sh
sh prepare-card.sh /Volumes/EOS_DIGITAL
```

(On Linux, the place where the card is mounted.) The script copies the files,
checks them, marks the card and ejects it. That is only the card: the camera
ignores it until step 2 is done as well. Marking needs your password,
because the first sector can't be reached otherwise. The script looks at the
sector first, changes 19 bytes and reads them back.

**On Windows**, copy everything that is *inside* the folder `card` to the top
level of the memory card. Then mark it with
[EOScard](https://www.softpedia.com/get/System/System-Miscellaneous/EOScard.shtml):
choose the card, tick *EOS_DEVELOP* and *BOOTDISK*, press *Save*. Without
EOScard: Magic Lantern's zip from step 2 also has `5dc.111.card_bootable.fir`.
Run in the camera the same way as the installer there, it marks the card.

The card now holds:

```
AUTOEXEC.BIN            the starter
FILMBACK/FILMBACK.BIN   the program
FILMBACK/FILMS/         the films
FILMBACK/VERSION.TXT    which Filmback this is, for programs on a computer or a phone
```

## 2. Turn the camera's start-up switch on, once

This is the only step that changes something in the camera, and it isn't
Filmback that does it. Magic Lantern's installer has done this on 5Ds since
2012.

1. Get *Beta 4* for the 5D from
   [Magic Lantern's forum](https://www.magiclantern.fm/forum/index.php?topic=1010.0).
   The first link there is dead. The moderator's note next to it has another.
   There is also [a copy on GitHub](https://github.com/kylesandrews/Super-Magic-Lantern).
2. Unzip it and check the one file you need. It is 942 bytes long, and
   `shasum -a 256 5dc.111.ML_INSTALL.fir` must say
   `045f1f183d732741122aae70be5a6be6afcce854eb526fcc79bb64e0232da847`.
   Decoded, that file does step for step what
   [Magic Lantern's source](https://github.com/reticulatedpines/magiclantern_simplified/blob/dev/installer/5DC.111/bootdisk.c)
   says. Don't use another one.
3. Put the card you just prepared back into the computer and copy **only**
   that file to its top level. Leave the `autoexec.bin` alone: it has the same
   name as Filmback's and would replace it. There may be only one `.fir` file
   on the card, and a Mac likes to add a hidden second one. This doesn't:

   ```sh
   cp -X 5dc.111.ML_INSTALL.fir /Volumes/EOS_DIGITAL/
   rm -f /Volumes/EOS_DIGITAL/._*
   diskutil eject /Volumes/EOS_DIGITAL
   ```
4. Card in, full battery in, mode dial on P. MENU, *Firmware Ver.*, SET, and
   say OK.
5. Watch the blue light.
   - **Steady**: the switch is on. The camera stays frozen like that.
   - **Blinking**: it was on before, and now it is off. Take the
     battery out and do it again.
   - **Blinking red**: a check failed, and it stopped before it wrote anything.
     Make sure that the firmware is 1.1.1.
   - **No light after a minute**: don't try again. Ask in an
     [issue](https://github.com/au12/Filmback-5DC/issues) first.
6. Switch off, take the battery out for ten seconds, put it back, switch on.
7. Press the trash button. Filmback says hello.
8. When the card is in your computer the next time, delete the `.fir` file, so
   that nobody turns the switch off by accident.

## 3. The first roll

Load a film, take photos, and put the camera down when the roll is full.
[Using it](using.md) has the rest. If you would like to try everything once, in a
sensible order, there is [a list](first-run.md); it also says what to send if
something is off.

## Updating

Run `prepare-card.sh` of the new version, or copy its two `.BIN` files and the
folder `FILMS` over the old ones. Leave the camera's start-up switch alone: it is
on already, and Magic Lantern's installer would turn it off. Rolls, prints,
settings and films of your own stay; so does a film of Filmback's that you have
changed, if you use the script. A roll that isn't developed yet gets the new
version's look, so develop first if you like it as it is. The version
before stays on the card too, as `PREVIOUS.BIN`: if a new one fails to start,
Filmback goes back to it by itself.

## More cards

Prepare as many as you like (step 1). Each card has its own rolls and
settings.

## Formatting

**Formatting a card in the camera removes Filmback from it**, with everything
else. The camera doesn't mind: it is a plain 5D with that card. Prepare the
card again to get Filmback back.

To make room without that, use *Erase all images* in Canon's playback for the
raws, and *Prints* → *Delete its prints* in Filmback for the prints.

## Getting rid of it

- **From a card:** format it in the camera. Don't just delete `AUTOEXEC.BIN`:
  with the mark still there and nothing to start, the camera stays dark until
  you take the card out.
- **From the camera:** run Magic Lantern's installer once more. A blinking
  blue light means the switch is off, as it left the factory.
