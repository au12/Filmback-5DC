# How it works

## Rolls

A roll is a note on the card: this film, this length, and the number of the
photo after which it was loaded. Which photos are on it, how many frames are
left and where the next roll begins are worked out from the files in `DCIM`
when you open Filmback. That is why nothing has to run while you shoot, why
the camera is as fast as ever, and why a roll can't get out of step with the
card.

## Developing a frame

A raw from the 5D holds 13 million numbers of 12 bits, one color each. A
print needs three colors for each of its 12.7 million dots, a film's idea of
them, grain, and all of it packed as a JPEG. The camera has a 106 MHz
processor without a floating point unit, 8 KB of fast memory for data, and
about 2 MB to spare.

1. **Read and meter.** The shooting data, the white balance, and a small
   picture inside the raw that shows where the bright lights are.
2. **Find the second half.** Canon stores the left half of the frame first and
   the right half after it. The engine skims through the left half to find
   where the right one begins, then reads both side by side. So it never needs
   the whole frame in memory, only 20 rows.
3. **Sixteen rows at a time:** unpack them, take out hot pixels, fill in the
   missing colors, add the glow around lights, calm the specks of color of a high
   ISO, look each color up in the film's table, add brightness through the film's
   curve, and grain, and pack the result as JPEG.
4. **Write** what is done to the card while the next rows are being worked on.

The film's look costs almost nothing extra per dot, because all of a recipe
goes into two tables first: one with 17 x 17 x 17 colors, one with 6,016 steps
of brightness. That takes about two seconds, once per roll.

Everything is worked out in whole numbers, on a logarithmic scale of light.
Highlights and shadows get the same care, and pushing a roll is an addition.

The loops that matter are written in ARM assembly and arranged around the
processor's small cache. Each has a plain C version that the tests hold it to,
bit for bit. A print from the camera and one made with the same raw on a
computer are identical, dot for dot.

## Cleaning up

It happens on the raw's own numbers, before the film and its grain.

- **Hot pixels** stand out from every neighbor of their color, and the pixels
  next to them know nothing of it. A star is softer than that and stays.
- **Specks of color** at a high ISO are pulled towards the colors next to them,
  but never further than the noise of this ISO and this brightness explains. So
  the edge of something red stays where it is. At a low ISO nothing is touched.
- **Noise in the brightness** stays. Under grain nobody can tell them apart, and
  taking it out takes detail along.

## Speed

Measured in the [virtual 5D](development.md#the-virtual-5d), which counts what
each instruction and each trip to memory costs on this processor. At full
size, 4368 x 2912:

| | |
|---|---|
| One frame, with card and screen | 15 to 18 seconds |
| of that, waiting for the card | 0.4 seconds |
| A roll of 36 | 9 to 10 minutes |
| The same frame without the assembly | twice as long |

**The first real 5D took 18 to 19 seconds for a frame,** a quarter more. A roll
of 36 was about 11 minutes then. That was before 0.3.2, whose grain, glow and
cleaning up added 4 to 5 % in the virtual one. 0.4.0 takes 4 % off again, with the
very same prints: 17.2 seconds became 16.6 there, with as little cache as the
camera can have. On a real one nobody has measured either yet.
Soup Engine's preview mode takes 11 to 13 seconds in the same virtual camera,
and its author reports 15 to 20 on a real one. *Write a report* writes down how
long frames really take, and how fast the camera's memory is.

For comparison, all in the virtual 5D: Soup Engine makes a print of 1 megapixel
from the camera's own preview in 11 to 13 seconds, and of 4.2 megapixels in 47.
From the raw it needs about 100 and 216 seconds for those sizes.

## On the camera's side

- **The screens** are drawn over Canon's own menu. To open, Filmback presses
  MENU on Canon's behalf and waits for the screen to be ready. It never
  switches the screen on or off itself. Magic Lantern has done it this way for
  many years.
- **The cartridges** are worked out dot by dot as they turn: a label wrapped
  around a cylinder, with light from the left. Its letters are outlines, so they
  can be of any size. A film's colors borrow a few of the screen's sixteen while it
  shows.
- **The contact sheet** takes the little picture that the camera puts into every
  raw and sends it through the film's own tables. That is a tenth of a second a
  frame, and as bright and in the same colors as the print, without its grain.
- **Large photos** are made of 384 x 256 dots, more than this screen can show.
  While a print develops, a copy of that size goes to `FILMBACK/PROOFS`, grain,
  glow, date and all. The screen has 16 colors at a time. Fourteen are picked for
  each photo: where it has much of a color, and also where it has a little of one
  that nothing else comes near, such as a cat's eyes. The rest is mixed out of dots.
  That takes about half a second a photo.
- **The date** is light, added to the raw before the film: orange lamps behind the
  film, a little soft, as in the date backs of the eighties. So it turns white on
  black and white film, has grain, and hardly shows on a bright sky.
- **Taking photos comes first.** Developing runs at a lower priority than
  anything of Canon's, and stops altogether while Filmback's screen is closed.
- **Memory** for developing, about 1 MB, is borrowed from Canon while a roll
  develops and given back at the end.
- **Three small tasks** do it all: one for the screen, one for the card, one
  for the developing.

[What is known about Canon's side](canon-5d.md) has the addresses and habits.
