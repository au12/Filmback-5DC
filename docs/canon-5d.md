# What is known about the camera

Notes for whoever works on the camera's side of Filmback. Nearly all of this
was found by other people. Where something comes from is said each time, because
some of it is wrong in places, and the next person will need to know what to
doubt.

- **ML**: [Magic Lantern](https://magiclantern.fm), its notes for the 5D
  (`platform/5DC.111`) and its build of 2012 for that camera
- **SE**: [Soup Engine](https://github.com/jiijii0/soup-engine), read off the
  ROM and tried on a real 5D
- **Adam**: his 5D with firmware 1.1.1, the first one Filmback ran on, on
  2026-12-24
- **ROM**: read off a copy of the ROM of Adam's camera, which stays with him
- **files**: four raws from a real 5D with firmware 1.1.1, others from the 350D
  and 400D, which are of the same kind, and what programs that read raws know
  about them (dcraw, LibRaw, ExifTool, dnglab)

No code of Canon's is in this repository, only addresses. Please keep it that
way: ROM dumps belong to Canon and can hold the owner's name.

## The machine

| | |
|---|---|
| Processor | DIGIC II, an ARM946E-S, ARMv5TE. No floating point unit |
| Clock | about 106 MHz, as the report measured it (Adam) |
| Caches | 8 KB each for data and instructions (Adam) |
| Memory | 32 MB at 0; the same past the cache at 0x10000000 (SE). 100 MB a second to read, 60 to write, 25 to read past the cache (Adam) |
| ROM | 8 MB at 0xFF800000 |
| Operating system | VxWorks |
| Raw | 4476 x 2954 samples of 12 bits, 4368 x 2912 of them picture |

## Starting

With the start-up switch on, Canon's start-up code looks at the card's first
sector. For FAT16, `EOS_DEVELOP` at byte 43 and `BOOTDISK` at 64; for FAT32, at
71 and 92. If they are there it loads `AUTOEXEC.BIN` to 0x800000 and jumps to
it. (ML) If the file is missing, it waits for ever, until the card is out: the
top display and the viewfinder work and it focuses, but the back screen, MENU
and PLAY are dead. (Adam)

`boot/start.S` then does what Canon's start-up does, call for call, with one
change: Canon's memory pool ends at 0x980000 instead of 0xA00000. The 512 KB
above are Filmback's: 16 KB for the starter, the rest for the main program.
It is the machine code of ML's 2012 build, byte for byte, in the same places.
`tests/boot-2012.txt` is a recording of what it does.

**Up to 0.2.0 it was a rewrite, and a real 5D didn't start it.** It did the same
steps in the virtual 5D. On Adam's camera Canon's firmware came up and worked,
and the start-up's first instructions ran (the blue light showed it), but
Filmback's task was never seen to run. ML's own build started from the same card.
What made the difference isn't known. The rewrite cleaned the cache once more,
looked for the firmware's version halfway, was a file of 8 KB instead of 216,
and had its code in other places.

ML's code doesn't look which firmware is in the camera, so Filmback doesn't
either.

Coming out of standby is a complete restart. (SE)

**Leave the card alone at first.** Canon brings the card up in steps while the
camera starts: a quick look first, then the real thing, from tasks of its own.
(ROM: `fmFastPrepare`, `fmFastMountCard`, `FSUmountDevice`) 0.2.1 waits half a
second before it opens its first file, and took whole rolls on a real 5D. 0.3.0
waited 0.2, and its main program ran up to 0.4 seconds sooner. With it photos were
taken, but none reached the card, and PLAY gave an *Err*. (Adam) That one caused
the other isn't proven, but it is the only thing of 0.3.0 that ran before those
photos. The starter is that of 0.2.1 again, byte for byte, and with it 0.3.1 worked well
on the same camera. (Adam) A test holds it there,
and the virtual 5D stops a program that uses the card sooner.

## Tasks and memory

- A task's stack comes out of the system's own memory. Nobody has written down
  how much of that is left. ML's build asks for nine stacks while the camera
  starts, 57 KB together, none above 8 KB; SE develops on 4 KB. Filmback has
  five with 8 KB each, and uses less than 2 KB of any.
- A task may start with its stack at an odd word. (SE's log shows one.) The
  compiler counts on an even one, so each of Filmback's begins by making it so.
- `AllocateMemory` has 2264 KB left on SE's camera with ML loaded, and refused
  2.2 MB in one piece. ML's build takes 675 KB in one. Filmback asks for 752 KB
  in five pieces, the largest 249 KB, and only while it develops.

## Buttons and dials

Canon's button task can't be hooked, so it is replaced by a copy of its loop
that looks at each event first. (ML) The rear dial calls a function through a
pointer at 0xF654; that is hooked too.

| Event | Number |
|---|---|
| Main dial | 0 back, 1 on |
| SET, MENU, INFO, JUMP, PLAY, trash | 2, 3, 4, 5, 6, 7 |
| Zoom in, zoom out | 8, 0xA |
| Joystick | 0xF up, then up-right, up-left, right, left, down-right, down-left, 0x16 down |

`GUI_Control(button, 0, mark, 0)` puts a press into Canon's queue. Filmback's
own carry a mark, so that it doesn't take them for a person's.

## The back screen

| | |
|---|---|
| The overlay | address at 0x29328. 720 x 240 shown, 4 bits a dot, the left dot in the low half |
| Shape of a dot | 2.25 times taller than wide |
| Palette | 16 registers from 0xC0F14080, written through with 1 to 0xC0F14078. Canon keeps a copy from 0x29380, 12 bytes an entry |
| Screen on | the word at 0xFCA0 |
| Overlay ready | the word at 0xF3A8 (SE) |

- Never switch the screen on or off directly. Press MENU on Canon's behalf and
  draw over its menu.
- Never put Canon's old palette back. Canon makes a new one each time the
  screen goes on. (ML)
- `BmpDDev_take` and `BmpDDev_give` go around changes to the palette.
- From MENU to the screen being on, a 5D took 50 to 70 ms (SE), or 100 ms the
  first time (Adam).
- Canon draws its menu bit by bit when it opens, and now and then later. ML goes
  over it five times, 20 ms apart. Filmback copies its page over it every 20 ms
  at first, then four times a second.
- The screen comes on just the same when nobody has pressed a button, a second or
  two after switching on. (Adam)
- Canon draws parts of its menu again now and then, and they show through for a
  moment until Filmback's next copy. 0.3.0 looked for that every 20 ms. It didn't
  stop the flashes, and the camera crashed now and then. (Adam) Whether the one
  caused the other isn't known; 0.3.1 is back to what 0.2.1 did.
- Its menu is really there, under Filmback's page. So no button may reach
  Canon, from the press that opens Filmback to the one that closes it.
- The screen is a TV signal in there: black is 16, white 235.

**The layer for photos,** below that one. All of this is read in the ROM of 1.1.1.
As far as we know nobody has used it on a real 5D for anything but Canon's own
playback, and Filmback only does when *Large photos* is on *All colors*:

| | |
|---|---|
| Which photo | `DisplayImagePhysicalScreen` 0xFFB0D9FC (address, left, top, width, height, function, its argument). Bit 0 of the answer: no |
| And it happens | 0xFFB0E070, after that. While the screen is on, it waits for the next picture |
| How Canon calls them | `RefreshImageVram` 0xFF93C458: (address, 0, 0, 720, 240, 0, 0), then the other |
| What is there now | the address at 0x29634, left, top, width and height behind it |
| A photo | 1080 bytes a row. 6 bytes for 4 dots: blue, Y, red, Y, Y, Y. The two colors have a sign, 0 is none |
| To see it | a color of the overlay whose top byte is 0, such as 0x00FC0000, lets it through |

- It stays on after playback, below Canon's menu, which covers all of it.
- Whether its black is 16 as well, or 0, isn't known. Filmback takes 16.

## Files

- **Reads can come back short, or empty,** while the card is busy. (SE) An
  empty one doesn't mean the end of the file. `read_at()` tries for a while.
- **The card reads and writes memory behind the cache.** What the processor
  has in its cache must go out before a write, and be forgotten before a read.
  (SE) Filmback gives the card buffers past the cache or cleans them line by
  line.
- **Writes come back before everything is written.** The buffer must stay as
  it is until the next call on that file.
- `FIO_FindNextEx` is at 0xFFAE6018. ML's notes have a wrong address for it.
  (SE)
- `FIO_FindFirstEx` returns a small number (1 or 5) when there is nothing, not
  -1. (SE)
- What `FIO_GetFileSize`, `FIO_RemoveFile` and `FIO_CreateDirectory` return is
  not known for certain. Filmback doesn't look.
- A file that is being written has size 0 until it is closed.
- No card access from the button task.
- ML looks whether a folder is there before it makes one, so Filmback does too.
- The ones that list folders are thin covers for VxWorks' `opendir` and
  `readdir`. (SE) The others probably are the same kind of thing.
- Canon ignores folders in `DCIM` whose names don't begin with a number from
  100 to 999. That is why prints go into `ROLL0001`.

## Properties

Canon's word for settings and events that tasks tell each other about. Some are
stored for good when they change. Filmback listens to two:

| Property | |
|---|---|
| 0x02010002 | the number of the last photo |
| 0x80010001 | 0: asked to switch off |

It sends one, and only if *Stay awake to develop* is on:

| Property | |
|---|---|
| 0x80030009 | auto power off: 2 not now, 1 as it is set |

That is what Canon's firmware does itself around erasing a photo: 2 before, 1
after, through the same function that Filmback uses. (ROM) It isn't a setting,
and nothing of it is stored. What 3 means isn't clear; Canon's part for the
cable uses it. Whether a 5D stays awake for minutes with it is still to be seen.

**0x80030024 does nothing on a 5D.** Later cameras take it as a sign of life.
Filmback 0.2 sent it, and the camera fell asleep all the same. (Adam) It is
nowhere in the ROM.

## Raw files

- Two slices, each 2238 samples wide: first the whole left half, then the whole
  right half, in one lossless JPEG. (files)
- Canon says the picture begins at 100, 39 in the sensor's frame. Filmback
  starts one row higher, so that a row with red comes first. What is left of it
  and above is covered, and tells what black is.
- White is 3692 for every ISO. In the raws from the real 5D, burnt-out parts are
  at 3845 or 3761, a little above that, and the covered rows are at 128. (files)
- White balance is in Canon's maker note, tag 0x4001: as shot at word 63, then
  the camera's own settings, daylight first, at 78 and every five words.
  (ExifTool)
- There is a small uncompressed picture, 384 x 256, in the sensor's own
  colors. The engine meters the light by it. What its numbers mean was measured
  in a 350D's raw, and is right for the real 5D's within 3 %. (files)
- The four raws from the real 5D, at ISO 100 and 400, are all as described here.
  Filmback reads each of their 13 million samples as LibRaw does.
  [dnglab](https://github.com/dnglab/dnglab) has the numbers of a fifth among
  its tests, and they agree.

## Speed

A frame from raw to print: 18 to 19.4 seconds over 36 frames on four rolls, of
which 0.06 waiting for the card. Baking a film took 2.1 to 2.3 seconds. (Adam) The virtual
5D says 14 to 15 for a frame, so the real one is about a quarter slower. Its
three prints were the same as `fbdev`'s, dot for dot.

## Not known yet

- What the photo layer does when a program uses it. Filmback puts Canon's photo
  back when it is done. If there was none, its own stays there, below the menu, and
  keeps its 253 KB. If the call never returns, the buttons are the camera's again
  after six seconds, and the setting is off at the next start.
- Whether 0x80030009 keeps it awake as long as a roll takes.
- What MENU does while the shutter button is half down. Filmback expects
  nothing, and lets the next press count.
- When the number of the last photo changes: at the shutter, or when the photo
  is on the card. Filmback makes do with both.
- Whether a file keeps its end when its top is written again. A print's
  thumbnail goes there last. Filmback looks at the file's size afterwards. If
  it is wrong, it makes that print again without a thumbnail, and leaves
  thumbnails out from then on.
- Whether a file may be open twice. Filmback reads the two halves of a raw
  through a handle each, and makes do with one if it must.
