# Changelog

## Not released yet

### Added
- **All that a fresh install needs is in the zip.** Magic Lantern's installer, which turns on the camera's start-up switch once, is in a folder of its own, `ml-installer`, unchanged and with a note on what it does. Before, you had to find it on the forum. It never goes on a card by itself: `prepare-card.sh` leaves it alone, and if the switch is on already you don't need it.

### Changed
- **Prints have names of their own.** `IMG_0042` becomes `FB_0042.JPG` in the roll's folder, and `FB2_0042.JPG` when you print it again on another film. Before, a print had the same name as the camera's own JPEG, and one of them could get lost when you copied both to a phone or a computer. Prints that are on your card keep their names. With *Prints go* on *Beside the raws* nothing changes: there Canon tells by the name that the two belong together.
- **The Film Lab** puts the film into the names of a whole roll's prints as well: `IMG_0042 Gold 200.JPG`.
- **The same words as on the EOS R.** *Rolls* on the first screen is now called *Prints*; it still lists every roll, also those that wait. *Help and faults* is *Help and report*, and *Save a report* is *Write a report*. Nothing works differently.

## v0.6.0 — 2026-12-30

Fourteen new films, and every color film has the chemistry of the real one underneath. Only what is red in a light glows now.

**What is new has only run in the virtual 5D so far.** The start is that of 0.5.0, byte for byte, and nothing has changed in what happens while you take photos.

**To update:** develop your rolls first, one that isn't developed yet gets the new look. Then run `prepare-card.sh` on your card. Leave the camera's start-up switch alone.

### Added
- **Fourteen new films,** 34 in all: Kodak ColorPlus 200, Verita 200D, Kodachrome 200, Aerochrome and HIE Infrared; Fujifilm Superia 1600 and Neopan 1600; Ilford Pan F Plus 50 and Ortho Plus 80; Agfa Ultra 50 and Vista 200; Harman Phoenix 200, CineStill 400D and Lomography 800. The infrared films guess: a 5D sees no infrared, so whatever is green glows. [Pictures of all](https://github.com/au12/Filmback-5DC/blob/main/docs/films.md)
- **Room for 56 films** on the shelf instead of 40, and cartridges for 14 more: Phoenix 200, Kodachrome 200, HIE Infrared and others. A recipe asks for one with `LABEL` 26 to 39. A film's file may be 4 KB at most now, not 6.
- **A new word for recipes:** `LAYERS` says how much red, green and blue light each layer of a film sees. Recipes without it print as before.
- **The card says which Filmback is on it,** in `FILMBACK/VERSION.TXT`. That is for programs that look at the card, such as [Magic Lantern Mobile](https://github.com/au12/Magic-Lantern-Mobile). The camera doesn't read it.

### Changed
- **The color films have the chemistry of the real ones underneath.** Each keeps its look, contrast and grain, and gets what sets the real film apart: which colors each of its layers sees, and how they hold each other back, by the makers' data sheets. They are further apart now: Kodachrome's skies lean toward teal, UltraMax is louder, Portra 160 quieter, Velvia's leaves glow. Black and white films are as they were. [Films](https://github.com/au12/Filmback-5DC/blob/main/docs/films.md) shows them all.
- **Halation is more like the real thing.** Only the red in a light glows now, as in film: a red lamp does, a green or a blue one hardly. The corners of a window no longer flare like lamps, and a bright sky or a white wall gets no red of its own. How strong a white lamp glows on CineStill is as it was.
- **A film that you have changed stays yours.** `prepare-card.sh` used to put Filmback's own film over one that you had changed under its old name, and the same with `ORDER.TXT`. Now yours stays, and it says so.

### Fixed
- **White squares in complete black.** With *Plain*, and with films of your own that let black be entirely black, small parts of a print where nothing got any light at all could come out white. The films that come with Filmback never go down to such a black, so their prints don't change.

## v0.5.0 — 2026-12-26

Photos fill the screen now, and you can tell what is what. That goes for the prints of a roll and for the contact sheet, where a frame opens large and gets lighter or darker while you watch.

**What is new has only run in the virtual 5D so far.** The start is that of 0.4.0, byte for byte, and nothing has changed in what happens while you take photos.

**To update:** run `prepare-card.sh` on your card. Leave the camera's start-up switch alone.

### Added
- **Look at the prints over the whole screen.** *Rolls*, then *Look at the prints*. The screen can only show 16 colors at a time, so Filmback picks 14 of them anew for each photo. Each one takes about half a second. Rolls that are developed already work as well; new ones are sharper, because a larger copy is kept for the screen.
- **A frame of the contact sheet, large.** SET opens it. Up and down make it lighter or darker while you watch, SET leaves it out or takes it back in, and the dial goes to the next one. MENU goes back to the sheet.
- **Large photos in all colors, to try.** *Large photos* in the settings puts them on the layer that Canon's playback uses, instead of the one for menus. As far as we know nobody has ever done that on a 5D, so it is off, and there is a way back whatever the camera answers. [What to look out for](https://github.com/au12/Filmback-5DC/blob/main/docs/using.md#large-photos-in-all-colors).

### Changed
- **The contact sheet has 12 frames on a page instead of 24,** each almost three times as large.
- **On the contact sheet, SET shows a frame large.** It used to leave it out; that is one press further now.

## v0.4.0 — 2026-12-24

Put the camera down when a roll is full, and it develops by itself. There is a contact sheet to choose from first, the date in the corner as film cameras burned it in, cartridges drawn after the real ones, and a Film Lab that develops whole rolls.

**What is new has only run in the virtual 5D so far.** The start is that of 0.3.2, byte for byte, and nothing has changed in what happens while you take photos. Still, try it with photos that don't matter first.

**To update:** run `prepare-card.sh` on your card. Leave the camera's start-up switch alone.

### Added
- **Develops by itself.** When a roll is full and the camera has been put down, the screen counts down 20 seconds and then develops. Any button but SET stops it, and so does taking a photo. On from the start; *When a roll is full* in the settings turns it off. It needs a camera that stays on: *Stay awake to develop*, or Canon's *Auto power off* on *Off*.
- **Contact sheet.** Every frame of the roll, small, on its film, before it is developed. Leave some out, make others lighter or darker by up to two stops. Off from the start: *Before developing* in the settings.
- **Date on the print.** Orange, amber or red dots, burned in as light on the film, so it gets the film's colors and grain. On black and white film it is white. Off from the start.
- **Film Lab: whole rolls.** Drop a folder or the whole card on the page, look through the contact sheet, leave some out, and take all prints home in a zip or a folder. A raw takes about half a second, four at a time, and is the camera's own print, dot for dot.
- **Film Lab: the camera's settings.** White balance, evening out, grain, glow, the date, and lighter or darker for each photo.
- **New words for recipes:** `WORDS` and `ACCENT3`, both for the cartridge.

### Changed
- **The cartridges look like the real ones.** All twenty are redrawn after the 35 mm cartridges of those films, with black caps, their colors and what they say, as a bow to films of which most aren't made any more. They aren't copies, and the makers have nothing to do with Filmback.
- **Tri-X 400 is a new recipe,** made by eye: deeper, grittier, darker skies.
- **Film Lab: easier to find your way.** It opens with film, photos and prints, in that order. The knobs are behind *Make a film*. Single photos are saved with one click, and JPEG prints keep the notes of the photo they are from. The cat is back.
- **The first screen names more waiting rolls in fewer words;** with two or more, the old line ran off the screen.

### Faster
- **Developing takes about 4 % less,** with the very same prints: 16.6 seconds a frame instead of 17.2 in the virtual 5D. The large steps are behind us; what is left is in the roadmap.

## v0.3.2 — 2026-12-24

Prints look more like film: new grain, new halation, and a clean picture underneath. The starter is the same as in 0.3.1, byte for byte, and nothing has changed in what happens while you take photos.

**To update:** run `prepare-card.sh` on your card. Leave the camera's start-up switch alone.

### Added
- **Hot pixels are taken out.** On 17 raws from a real 5D that was 1 to 75 in nearly every photo. Stars stay.
- **Specks of color at a high ISO are calmed** before the film and its grain go on top, no further than the noise of that ISO explains, so the edges of colors stay sharp. At a low ISO nothing is touched.

### Changed
- **Grain is random now.** Tens of thousands of soft specks of many sizes, in two layers that never meet the same way twice, instead of one pattern over and over. Color films have specks of color, too. Set against a scan of real CineStill 800T, and stronger than before on most color films.
- **Halation works as it does in film.** The light that bounces back comes in a ring: a small lamp has a dark gap and then a red edge, a large one a full halo, orange close by and red farther out. Lamps glow; bright skies and white walls hardly do. Before, everything bright got the same flat red.
- **A print takes 4 to 5 % longer,** less than a second. Prints are 10 to 40 % larger as files, because grain doesn't compress; strong black and white films up to 70 %.
- **Film Lab: the grain, the glow and their two pads come from the camera's own engine,** and there are sharper photos to try them on, among them a launch pad at night.

### Fixed
- **Film Lab: the magnifier shows the print.** Grain and glow stay where they are when you move it, dot for dot.

## v0.3.1 — 2026-12-24

**Don't use 0.3.0.** On a real 5D it crashed now and then, and photos taken with it never reached the card. This version starts exactly as 0.2.1 did, which took whole rolls without that. It passed every test, but it hasn't been in a real camera yet: please try it with photos that don't matter first.

**To update:** save your photos, format the card in the camera, and run `prepare-card.sh`. Formatting matters after a crash, because the card's list of files may be damaged. Leave the camera's start-up switch alone.

### Fixed
- **The start is that of 0.2.1 again, byte for byte.** 0.3.0 was half a second quicker, and used the card while Canon was still getting it ready. That is the most likely reason for the lost photos and the *Err*. The start picture is as slow as before.
- **No more looking at the screen every 20 ms.** That was meant to hide flashes of Canon's menu, didn't, and may have caused crashes. The flashes are harmless.
- **The screen for a full roll waits longer:** until the camera has been left alone for eight seconds and the card's light is out, so that a burst can be saved first. The blue light still blinks at once.
- **Filmback leaves the card alone if you take a photo right after switching on.** It used to save its log then.

### Added
- **The log says how many photos were taken** since it last looked, beside how many raws are on the card, so that a lost one shows.

## v0.3.0 — 2026-12-24

Real films on the shelf, as cartridges that turn, with new colors. A full roll says so on the screen. And the Film Lab, a web page to make your own films: https://au12.github.io/Filmback-5DC/

**To update:** run `prepare-card.sh` on your card. Leave the camera's start-up switch alone: running Magic Lantern's installer again would turn it off.

### Added
- **A screen for a full roll.** The blue light blinks as before, then the screen comes on by itself and stays until you press something. SET develops the roll, any other button sends it away. It waits while you look at a photo or have a finger on the shutter button. *When a roll is full* in the settings has *Light only* and *Nothing* as well.
- **Twenty films by their real names.** Portra 160, 400 and 800, Gold 200, UltraMax 400, Ektar 100, Pro 400H, Superia 400, CineStill 800T, Vision3 500T, Kodachrome 64, Ektachrome E100, Provia 100F, Velvia 50, Tri-X 400, HP5 Plus, FP4 Plus, T-Max 100, Acros 100 and Delta 3200.
- **Cartridges.** Every film is a 35 mm cartridge, shaded and turning, on the shelf, on the first screen, in the darkroom and beside each roll. The labels are Filmback's own designs, not the makers'.
- **Film Lab.** Curves, colors, grain, glow and the cartridge's label, on a web page, on a computer or a phone. Open your own JPEG or 5D raw; the big button makes the very print that the camera will make, in half a second. Photos never leave your computer. It opens Soup Engine's recipes, too.
- **New words for recipes:** `MIX`, `FADE`, `MAKER`, `ISO`, `KIND`, `LABEL`, `ACCENT2`. Old recipes still work.

### Changed
- **All colors, curves, grain and glow are new.** Hues were fitted to the RawTherapee film simulation tables, tones to what is known of each film, and for Portra 400 and Gold 200 also to scans of real rolls. Gold 200, UltraMax 400, Pro 400H, CineStill 800T and Vision3 500T had no table of their own and are tuned by hand. How close they are is in the docs.
- **Glow around lights** now has a tight, bright ring and a faint, wide one, and small lamps count. On CineStill they get the red halo it is known for.
- **Grain** is clumped, as in film, and no longer looks like noise.
- **The films of before are gone from the shelf,** unless you had changed one. Rolls that were on them move to the new ones: Honey 200 to Gold 200, Linen 400 to Portra 400, Matinee 800 to CineStill 800T, and so on. Prints that are done stay as they are.

### Fixed
- **Stay awake to develop** did nothing on a real 5D: it used a message of later cameras. It now uses the one that Canon's own firmware uses while it erases photos, found in a copy of a 5D's ROM. That hasn't been tried on a real 5D yet, so it stays off until you turn it on.
- **Canon's menu showed through for a moment** now and then. Filmback notices within 20 ms and draws its page again.

### Faster
- **The start picture** at switch-on comes about half a second sooner, and so does everything else after switching on.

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
