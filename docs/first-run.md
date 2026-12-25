# The first-run list

One real 5D has been through most of this list, with 0.2.1. 0.3.0 crashed on it and
lost photos. 0.3.1 worked well on it again. With
a newer version, please begin at the top. Lines marked **new** haven't
been tried on any. The list goes from the harmless to the interesting. Stop at anything that looks wrong, and see
[Troubleshooting](troubleshooting.md).

Use a card with nothing on it that you need, and a full battery.

**It starts**

- [ ] The camera starts with the prepared card, and shows its settings on the
      top display as always.
- [ ] It takes a photo, in RAW. The photo shows in playback.
- [ ] Trash opens Filmback: for a second a frame of film, half colored squares
      and half mountains, then *Your 5D shoots film now.* Text is sharp, colors
      look right, nothing flickers.
- [ ] Trash closes it. A half-press closes it too, and the camera focuses at
      once.
- [ ] MENU on Filmback's first screen goes on to Canon's menu, and that works
      as always.
- [ ] In playback, trash still offers to erase.
- [ ] Switch off. The card light goes out as it should. Switch on again, twice.

**A report, now**

- [ ] INFO, *Save a report*. It writes `FILMBACK/REPORT.TXT`: the camera's
      processor, memory and speed, and Filmback's log. Nothing personal is in
      it.

**A roll**

- [ ] In Canon's menu, set *Auto power off* to *Off*.
- [ ] Load a film, 12 frames. The cartridges turn as you go along the shelf. Take five photos of different things: daylight,
      a face, a lamp in a dark room.
- [ ] Shoot a burst. It must be as fast and as long as without Filmback.
- [ ] Filmback counts the frames correctly.
- [ ] *Develop.* Each print appears from the top down. Note how long the first
      one takes.
- [ ] In the middle of a frame, half-press and take a photo. Open Filmback
      again: developing goes on.
- [ ] Put the card in a computer. The prints in `DCIM/ROLL0001` are 4368 x
      2912, look like the photos, and open in your usual programs.
- [ ] The raws open too.

**The rest**

- [ ] Leave the camera alone until it falls asleep, then wake it with a
      half-press. Trash still opens Filmback.
- [ ] Open the card door while Filmback is open. Close it. The camera recovers.
- [ ] Tap trash three times right after switching on: Filmback stays away until
      the next time.
- [ ] Switch off while a roll develops. Switch on: *Develop* goes on.
- [ ] **New:** Set *Auto power off* back to *1 min.* and *Stay awake to develop* to
      *On*, and develop at least five frames. Does the camera stay awake? And
      does it fall asleep as always a minute after it is done?
- [ ] **New:** Fill a roll of 12. The blue light blinks, then a screen says that
      the roll is full. Go on taking photos while it is about to come up: is
      anything in the way? Any button but SET sends it away.
- [ ] **New:** Fill another one and put the camera down. After the countdown it
      develops by itself. Half-press in the middle: it is ready for a photo at once.
- [ ] **New:** Set *Before developing* to *Contact sheet* and develop. The small
      pictures come up. Leave one out, make one lighter. Do the prints agree?
- [ ] **New:** Set *Date on the print* to *Orange* and develop a frame. The date is
      at the bottom right, and it is the right one.
- [ ] Set *Start picture* to *When the camera starts*, and switch off and on.
      The frame of film shows by itself for a moment, then the screen is dark.
      Let the camera fall asleep, wake it with the shutter button and take a
      photo at once. Is anything in the way?
- [ ] Take a photo with a card that has no Filmback on it.

**What helps most afterwards**

Open an [issue](https://github.com/au12/Filmback-5DC/issues) with
`FILMBACK/REPORT.TXT`, and say which line of this list went wrong, if any. If a
print looks wrong, its raw helps as well.

Please don't attach `ROM1.BIN` anywhere public. It is a copy of Canon's
firmware, and it can hold your name and the camera's serial number.
