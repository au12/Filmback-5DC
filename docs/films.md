# Films

Thirteen come with Filmback. Each is a small text file in `FILMBACK/FILMS` on
the card. Change them, delete them, or write your own.

They are impressions of what such films are known for. None is measured from
the real thing, and none is the real thing. *Leans towards* says where the
idea came from; those names belong to their owners.

The four photos are the same every time: a red cup on wood, a cat, a rocket at
dusk under floodlights, and the space station above an aurora. ([Where they
are from.](photos/README.md))

## Linen 400

Soft light on faces. The film for people. Leans towards Kodak Portra 400.

![Linen 400](films/linen400.jpg)

## Honey 200

The film from the drugstore, holidays and birthdays. Leans towards Kodak Gold 200.

![Honey 200](films/honey200.jpg)

## Mint 400

Airy and pale, with cool shadows and clean greens. Leans towards Fujifilm Pro 400H.

![Mint 400](films/mint400.jpg)

## Corner 400

Whatever the corner shop had. Green shadows, cool and casual. Leans towards Fujifilm Superia 400.

![Corner 400](films/corner.jpg)

## Carmine 100

Crisp, fine and loud, for travel and color. Leans towards Kodak Ektar 100.

![Carmine 100](films/carmine.jpg)

## Studio 100

A neutral slide. Clean whites, honest color, a little snap. Leans towards Fujifilm Provia 100F and Kodak Ektachrome E100.

![Studio 100](films/studio.jpg)

## Alpine 50

Slide film for landscapes. Deep, dense and saturated. Leans towards Fujifilm Velvia 50.

![Alpine 50](films/alpine50.jpg)

## Postcard 64

The colors of old travel magazines. Leans towards Kodak Kodachrome 64.

![Postcard 64](films/postcard.jpg)

## Matinee 800

Cinema film after dark. Lights bleed red, shadows go teal. Leans towards CineStill 800T and Kodak Vision3 500T.

![Matinee 800](films/matinee.jpg)

## Newsprint 400

Reportage. Punchy grays and honest grain. Leans towards Kodak Tri-X 400.

![Newsprint 400](films/newsprnt.jpg)

## Silver 100

Smooth tones and deep blacks, with a yellow filter's sky. Leans towards Fujifilm Acros 100 and Kodak T-Max 100.

![Silver 100](films/silver.jpg)

## Midnight 3200

Made for no light at all. Coarse and black. Leans towards Ilford Delta 3200.

![Midnight 3200](films/midnight.jpg)

## Plain

No film at all. The camera's own colors, as clean as they come.

![Plain](films/plain.jpg)

## Your own

A film is a text file: one key and its values a line, `#` for a comment. The
quickest way is to copy one that is close and change a few numbers.

```
# My film: warm, soft, a little faded.
NAME       Backyard 200
DESC       Warm and soft, for the garden
ACCENT     240 160 90
CONTRAST   92
CURVE      0 10  64 68  128 134  192 200  255 248
SAT        95
HUE_SAT    100 100 85 90 90 95
SPLIT_SH   3 0 -4
SPLIT_HI   3 1 -4
GRAIN      20
GRAIN_SIZE 34
```

Save it as `BACKYARD.FLM` in `FILMBACK/FILMS`. The name may have up to 24
characters, ending included, and must not begin with `.` or `_`: that is what a
Mac calls its own leftovers. The shelf holds 40 films; `ORDER.TXT` says which
come first, and the others follow by name.

| Key | Values | |
|---|---|---|
| `NAME` | up to 19 characters | needed; everything else can be left out |
| `DESC` | up to 55 characters | the line under the name |
| `ACCENT` | red green blue, 0 to 255 | the film's color on the screen |
| `WB` | `AS_SHOT` `DAYLIGHT` `SHADE` `CLOUDY` `TUNGSTEN` `FLUORESCENT` `FLASH` | the light it is made for. Counts only when the setting *White balance* is *The film's* |
| `EXPOSURE` | -3 to 3 | stops lighter or darker |
| `CONTRAST` | 40 to 200 | of the base print; 100 is normal |
| `CURVE` | pairs, 0 to 255 | in, out, in, out ... up to 20 pairs. A straight line changes nothing |
| `CURVE_R` `CURVE_G` `CURVE_B` | the same | for one color, after the common curve |
| `SAT` | 0 to 400 | how much color, in percent |
| `HUE_SAT` | six, 0 to 400 | the same for reds, yellows, greens, cyans, blues, magentas |
| `HUE_ROT` | six, -120 to 120 | turns those hues, in degrees |
| `HUE_LUM` | six, 0 to 400 | makes them lighter or darker, in percent |
| `SPLIT_SH` | red green blue | a tint for the shadows, on the scale of 0 to 255. Small numbers do a lot |
| `SPLIT_HI` | red green blue | a tint for the highlights |
| `BW` | red green blue, in percent | black and white, with this much of each color in the gray. `BW 46 46 8` darkens skies like a yellow filter |
| `HALATION` | amount, threshold, radius | the glow around lights: how strong (0 to 400), how bright a spot must be (0 to 254), how far it reaches (1 to 64) |
| `HAL_TINT` | red green blue, 0 to 255 | the glow's color |
| `GRAIN` | 0 to 100 | how strong |
| `GRAIN_SIZE` | 0 to 100 | how coarse |
| `SHARP` | 0 to 100 | how crisp |

The keys mean the same as in Soup Engine's `.fs` files, so those work here too:
drop them in the folder. There is a
[web page to make them with](https://jiijii0.github.io/soup-stocks/). They will
look close to what Soup Engine makes of them but not the same, because the
print underneath is a different one.

If a recipe has a mistake, Filmback leaves that film off the shelf and says
which line it was in the report (INFO, *Save a report*).

### Trying one without the camera

On a computer with gcc, `make host` builds the engine as a program:

```sh
build/fbdev FILM.FLM IMG_0001.CR2 print.jpg
```

The print is the one the camera would make, dot for dot. It takes a raw from
an EOS 5D and no other camera.
