/*
 * can.c - film cartridges: a cylinder with black caps, a label that wraps
 * around it, and the film coming out of its slot.
 *
 * Nothing is stored as a picture. Every column of dots knows which way that
 * part of the cylinder faces, so a cartridge can be drawn at any size and
 * turned around. A label is a list of bands and words; its letters are
 * outlines (letters.c). labels[] holds one for each film in FILMBACK/FILMS,
 * drawn after the real cartridge as a bow to it, and eight for films that
 * people make themselves. The Film Lab draws the same list, larger.
 *
 * The screen has sixteen colors. A cartridge has up to three of its own, and
 * takes a darker one of each for the side away from the light if there is
 * room. They go into places of the palette that a screen without photographs
 * doesn't use.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

static int abs_(int v) { return v < 0 ? -v : v; }

/* ------------------------------------------------------------- labels
 *
 * a: around, 256 is a quarter turn, 0 the front, less is further left.
 * v: down, 0..255. Sizes: how tall a capital is, in the same measure as a.
 * The words run up the cartridge, as on real ones. */

/* the front of the cartridge ends at 256, and what is seen well at about 200 */
enum { EDGE = 330 };

const can_label labels[FB_LABELS] = {
    /* 0..7: for films of your own */
    [0] = { L_C1, { {-512, 512, 0, 16, L_C2, SOLID}, {-512, 512, 236, 256, L_C2, SOLID} },
        { {5, 226, 78, L_TEXT, 0, "%W"}, {-105, 226, 34, L_TEXT, ITALIC, "%M"}, {105, 226, 40, L_TEXT, 0, "%i"}, {105, 116, 26, L_TEXT, 0, "%K"} } },
    [1] = { L_C1, { {-512, 512, 170, 256, L_C2, SOLID}, {-512, 512, 164, 170, L_WHITE, SOLID} },
        { {0, 154, 74, L_TEXT, 0, "%W"}, {-110, 154, 32, L_TEXT, ITALIC, "%M"}, {105, 154, 40, L_TEXT, 0, "%i"} } },
    [2] = { L_C1, { {62, 142, 0, 256, L_C2, SOLID}, {148, 160, 0, 256, L_C2, SOLID} },
        { {-12, 238, 82, L_TEXT, 0, "%W"}, {-120, 238, 36, L_TEXT, ITALIC, "%M"}, {102, 238, 46, L_TEXT2, 0, "%i"} } },
    [3] = { L_BLACK, { {-EDGE, -100, 0, 256, L_C1, SOLID}, {-512, 512, 0, 34, L_C1, SOLID} },
        { {8, 238, 82, L_WHITE, 0, "%W"}, {-150, 238, 36, L_TEXT, ITALIC, "%M"}, {105, 238, 40, L_C1, 0, "%i"}, {105, 160, 24, L_LIGHT, 0, "%K"} } },
    [4] = { L_WHITE, { {-EDGE, -90, 0, 256, L_C1, SOLID}, {70, EDGE, 0, 256, L_C1, SOLID}, {58, 64, 0, 256, L_C2, SOLID} },
        { {-14, 238, 78, L_BLACK, 0, "%W"}, {-140, 238, 40, L_TEXT, ITALIC, "%M"}, {112, 238, 50, L_TEXT, 0, "%i"}, {165, 238, 24, L_TEXT, 0, "%K"} } },
    [5] = { L_C1, { {60, 76, 0, 256, L_C2, SOLID}, {90, 106, 0, 256, L_C2, SOLID}, {120, 136, 0, 256, L_C2, SOLID} },
        { {-10, 238, 82, L_TEXT, 0, "%W"}, {-120, 238, 36, L_TEXT, ITALIC, "%M"}, {175, 238, 40, L_TEXT, 0, "%i"} } },
    [6] = { L_C1, { {-230, 10, 0, 110, L_C2, ROUND}, {-512, 512, 240, 256, L_BLACK, SOLID} },
        { {0, 226, 72, L_TEXT, 0, "%W"}, {-105, 226, 34, L_TEXT, ITALIC, "%M"}, {100, 226, 44, L_TEXT, 0, "%i"} } },
    [7] = { L_BLACK, { {-215, -165, 0, 256, L_C2, DASHES}, {110, EDGE, 0, 256, L_C1, SOLID} },
        { {10, 238, 80, L_C1, 0, "%W"}, {-100, 238, 34, L_WHITE, ITALIC, "%M"}, {155, 238, 50, L_TEXT, 0, "%i"}, {80, 238, 22, L_LIGHT, 0, "%K"} } },

    /* Portra and Ektar: black, a yellow edge, the name large in white */
    [8] = { L_BLACK, { {-EDGE, -140, 0, 256, L_C1, SOLID} },
        { {12, 240, 82, L_WHITE, 0, "%W"}, {-88, 240, 34, L_WHITE, ITALIC, "Kodak Professional"}, {100, 240, 24, L_LIGHT, 0, "Color Negative Film"}, {100, 42, 24, L_LIGHT, 0, "C-41"} } },
    /* Gold: yellow all over */
    [9] = { L_C1, { {-EDGE, -178, 0, 256, L_C2, SOLID}, {160, 172, 0, 256, L_C2, SOLID} },
        { {-122, 240, 38, L_BLACK, ITALIC, "DX %i 36"}, {-64, 240, 18, L_BLACK, 0, "35mm color print film"}, {10, 240, 86, L_BLACK, BOLD, "%i"}, {10, 118, 52, L_C2, BOLD, "GOLD"}, {104, 240, 60, L_BLACK, BOLD, "Kodak"} } },
    /* UltraMax: a blue band and a red line on yellow */
    [10] = { L_C1, { {-105, 48, 0, 256, L_C2, SOLID}, {48, 68, 0, 256, L_C3, SOLID} },
        { {-160, 240, 34, L_BLACK, ITALIC, "DX %i 36"}, {-60, 240, 56, L_WHITE, BOLD, "ULTRAMAX"}, {14, 240, 52, L_C1, BOLD, "%i"}, {118, 240, 64, L_BLACK, BOLD, "Kodak"} } },
    /* Pro 400H: white, black, green; the name in cream */
    [11] = { L_BLACK, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {66, EDGE, 0, 256, L_C1, SOLID} },
        { {-160, 240, 34, L_BLACK, ITALIC, "36 135"}, {-32, 240, 80, L_C2, BOLD, "%W"}, {38, 240, 17, L_WHITE, 0, "COLOR NEGATIVE FILM"}, {106, 240, 34, L_C2, 0, "FUJICOLOR Professional"}, {168, 240, 32, L_WHITE, 0, "FUJIFILM"} } },
    /* Superia: white and spring green */
    [12] = { L_C1, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {-190, -138, 14, 50, L_C2, SOLID} },
        { {-164, 240, 40, L_BLACK, ITALIC, "36 CH135"}, {-164, 45, 26, L_WHITE, ITALIC, "DX"}, {-14, 240, 74, L_BLACK, ITALIC | BOLD, "X-TRA %i"}, {74, 240, 52, L_WHITE, BOLD, "SUPERIA"}, {-84, 240, 16, L_C2, 0, "FOR COLOR PRINTS"}, {134, 240, 28, L_WHITE, 0, "FUJICOLOR"} } },
    /* CineStill 800T: black, a red perforated edge and a red band */
    [13] = { L_BLACK, { {-222, -172, 0, 256, L_C1, DASHES}, {104, EDGE, 0, 256, L_C2, SOLID} },
        { {-28, 240, 78, L_C1, ITALIC | BOLD, "%iTungsten"}, {-132, 240, 22, L_WHITE, 0, "PUSH EI-1 EI-2 EI-3"}, {40, 240, 18, L_WHITE, 0, "Xpro C-41"}, {70, 240, 18, L_WHITE, 0, "color film for low light"}, {144, 240, 50, L_WHITE, 0, "CineStill"} } },
    /* Vision3: gray, with purple around the corner */
    [14] = { L_DARK, { {-EDGE, -118, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_C1, SOLID} },
        { {-164, 240, 34, L_BLACK, ITALIC, "5219 135-36"}, {-78, 240, 40, L_WHITE, 0, "KODAK"}, {-20, 240, 58, L_C1, BOLD, "VISION3"}, {50, 240, 58, L_WHITE, BOLD, "%iT"}, {118, 240, 20, L_LIGHT, 0, "COLOR NEGATIVE FILM  ECN-2"}, {14, 38, 26, L_BLACK, 0, "ECN-2"} } },
    /* Kodachrome: cream, coral stripes and a coral band */
    [15] = { L_C2, { {-EDGE, -58, 0, 256, L_C1, STRIPES}, {20, 176, 0, 256, L_C1, SOLID}, {-190, -112, 120, 246, L_C2, SOLID} },
        { {-150, 240, 54, L_C1, ITALIC | BOLD, "Kodak"}, {-36, 240, 18, L_BLACK, 0, "PROCESS K-14 - PREPAID KODAK PROCESSING"}, {-4, 240, 18, L_BLACK, 0, "KODACHROME 64 - KR 135-36"}, {72, 240, 46, L_WHITE, BOLD, "Kodachrome"}, {76, 70, 26, L_WHITE, 0, "36 EXP"}, {130, 78, 50, L_BLACK, BOLD, "%i"} } },
    /* Ektachrome: black, with orange around the corner */
    [16] = { L_BLACK, { {-EDGE, -122, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_C1, SOLID} },
        { {-162, 240, 34, L_BLACK, ITALIC, "Kodak Professional"}, {-84, 240, 38, L_WHITE, ITALIC, "EKTACHROME"}, {16, 240, 94, L_WHITE, BOLD, "E%i"}, {106, 240, 20, L_C1, 0, "COLOR REVERSAL FILM"}, {14, 38, 28, L_BLACK, 0, "E-6"} } },
    /* Provia: white, green, blue */
    [17] = { L_WHITE, { {-128, -72, 0, 256, L_C2, SOLID}, {-72, 36, 0, 256, L_C1, SOLID}, {110, 176, 0, 256, L_C2, SOLID}, {176, EDGE, 0, 256, L_C1, SOLID} },
        { {-164, 240, 32, L_BLACK, ITALIC, "36 RDPIII 135"}, {-100, 240, 34, L_WHITE, 0, "FUJICHROME"}, {-18, 240, 70, L_WHITE, 0, "%W"}, {72, 240, 20, L_BLACK, 0, "COLOR REVERSAL FILM  PROCESS CR-56/E-6"}, {142, 240, 38, L_WHITE, 0, "FUJIFILM"} } },
    /* Velvia: green on white, the name in black */
    [18] = { L_WHITE, { {-145, 30, 0, 256, L_C1, SOLID}, {184, EDGE, 0, 256, L_C1, SOLID} },
        { {-176, 240, 32, L_BLACK, ITALIC, "36"}, {-92, 240, 44, L_WHITE, ITALIC, "FUJIFILM FUJICHROME"}, {-40, 240, 19, L_WHITE, 0, "COLOR REVERSAL FILM  PROFESSIONAL"}, {-4, 240, 19, L_WHITE, 0, "ISO 50/18"}, {90, 240, 80, L_BLACK, BOLD, "%W"} } },
    /* Tri-X: yellow under a white rim, 400TX in green */
    [19] = { L_C1, { {-512, 512, 0, 46, L_WHITE, SOLID} },
        { {-160, 240, 40, L_C2, ITALIC, "%i"}, {-6, 240, 96, L_C2, BOLD, "%iTX"}, {76, 240, 20, L_BLACK, 0, "TRI-X  BLACK & WHITE NEGATIVE FILM"}, {124, 240, 34, L_C3, 0, "Kodak Professional"}, {14, 42, 28, L_BLACK, 0, "B&W"}, {-112, 240, 16, L_BLACK, 0, "NOTES"} } },
    /* T-Max: white, a yellow side, 100TMAX in black */
    [20] = { L_WHITE, { {-EDGE, -72, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_LIGHT, SOLID} },
        { {-150, 240, 32, L_BLACK, ITALIC, "100TMX  36"}, {14, 240, 82, L_BLACK, BOLD, "%iTMAX"}, {92, 240, 20, L_BLACK, 0, "BLACK & WHITE NEGATIVE FILM"}, {134, 240, 28, L_BLACK, 0, "Kodak Professional T-MAX"}, {14, 38, 28, L_BLACK, 0, "B&W"} } },
    /* HP5: light gray, a checkered column */
    [21] = { L_LIGHT, { {20, 88, 0, 176, L_BLACK, CHECKERS} },
        { {-138, 240, 58, L_BLACK, ITALIC | BOLD, "ILFORD"}, {-44, 240, 88, L_C1, ITALIC | BOLD, "HP5"}, {54, 240, 40, L_BLACK, ITALIC, "PLUS"}, {130, 240, 38, L_BLACK, 0, "%i"}, {130, 188, 32, L_BLACK, 0, "BLACK & WHITE FILM"} } },
    /* FP4: black, the name in pale blue */
    [22] = { L_BLACK, { {0, 0, 0, 0, L_C1, SOLID} },
        { {-138, 240, 58, L_WHITE, ITALIC | BOLD, "ILFORD"}, {-36, 240, 96, L_C1, ITALIC | BOLD, "FP4"}, {-20, 112, 52, L_C1, ITALIC, "plus"}, {70, 240, 56, L_WHITE, 0, "%i"}, {130, 240, 26, L_LIGHT, 0, "BLACK & WHITE FILM"} } },
    /* Delta: white, a purple edge */
    [23] = { L_WHITE, { {-EDGE, -150, 0, 256, L_C1, SOLID}, {-22, 52, 204, 240, L_C1, TRIANGLE} },
        { {-96, 240, 56, L_BLACK, ITALIC | BOLD, "ILFORD"}, {16, 196, 74, L_C2, BOLD, "%W"}, {92, 240, 42, L_C1, 0, "PROFESSIONAL"}, {142, 240, 28, L_BLACK, 0, "BLACK & WHITE FILM"}, {-182, 240, 24, L_WHITE, ITALIC, "EI 3200/36  36 EXP"} } },
    /* Acros: green, white, black */
    [24] = { L_DARK, { {-EDGE, -72, 0, 256, L_C1, SOLID}, {-72, 38, 0, 256, L_WHITE, SOLID} },
        { {-168, 240, 34, L_WHITE, ITALIC, "FUJIFILM NEOPAN"}, {-112, 240, 48, L_WHITE, ITALIC | BOLD, "%i B/W"}, {-16, 240, 82, L_BLACK, 0, "ACROS"}, {74, 240, 24, L_WHITE, 0, "ULTRA FINE GRAIN"}, {122, 240, 24, L_WHITE, 0, "FILM FOR BLACK & WHITE PRINTS"} } },
    /* no film at all: a tin loaded by hand, with a strip of tape */
    [25] = { L_LIGHT, { {-96, 104, 30, 226, L_C2, SOLID} },
        { {-6, 208, 84, L_BLACK, 0, "%W"}, {74, 208, 30, L_BLACK, ITALIC, "no film"} } },
    /* Kodak Infrared: yellow and black, and the warning everybody remembers */
    [26] = { L_C1, { {-EDGE, -128, 0, 256, L_BLACK, SOLID}, {66, 112, 0, 256, L_C2, SOLID} },
        { {-164, 240, 32, L_C1, ITALIC, "HIE 135-36"}, {-88, 240, 52, L_BLACK, BOLD, "Kodak"}, {-88, 122, 28, L_BLACK, 0, "High Speed"}, {-6, 240, 82, L_C2, BOLD, "Infrared"}, {89, 240, 24, L_WHITE, 0, "OPEN IN TOTAL DARKNESS"}, {140, 240, 24, L_BLACK, 0, "%K"} } },
    /* Phoenix: white letters on fire */
    [27] = { L_C1, { {-EDGE, -96, 0, 256, L_C2, STRIPES}, {80, EDGE, 0, 256, L_C2, STRIPES}, {-96, 80, 0, 24, L_C2, SOLID} },
        { {-72, 240, 36, L_WHITE, BOLD, "HARMAN"}, {8, 240, 90, L_WHITE, 0, "PHOENIX"}, {86, 240, 28, L_WHITE, BOLD, "ISO %i COLOR FILM"} } },
    /* Infrared Ektachrome, which was Aerochrome in a cartridge: blue, with a yellow box */
    [28] = { L_C1, { {-150, -84, 118, 244, L_C2, SOLID}, {166, EDGE, 0, 256, L_C2, SOLID} },
        { {-117, 234, 46, L_C1, BOLD, "Kodak"}, {-117, 100, 30, L_WHITE, 0, "EIR 135-36"}, {-32, 240, 66, L_C2, BOLD, "%W"}, {42, 240, 52, L_C2, 0, "Infrared Film"}, {112, 240, 22, L_WHITE, 0, "%K"} } },
    /* Ultra 50: white, a red side, an orange line */
    [29] = { L_WHITE, { {-EDGE, -110, 0, 256, L_C1, SOLID}, {-110, -96, 0, 256, L_C2, SOLID}, {150, EDGE, 0, 256, L_C1, SOLID} },
        { {-154, 240, 44, L_WHITE, BOLD, "AGFA"}, {-60, 240, 34, L_BLACK, 0, "AGFACOLOR"}, {16, 240, 88, L_C1, BOLD, "ULTRA"}, {16, 78, 88, L_BLACK, BOLD, "%i"}, {86, 240, 24, L_BLACK, 0, "PROFESSIONAL"}, {122, 240, 20, L_BLACK, 0, "%K"} } },
    /* Ortho Plus: white, the name in dark red, PLUS in a black box */
    [30] = { L_WHITE, { {24, 84, 104, 244, L_BLACK, SOLID}, {-EDGE, -178, 0, 256, L_BLACK, SOLID} },
        { {-106, 240, 70, L_BLACK, BOLD, "ILFORD"}, {-22, 240, 72, L_C1, BOLD, "ORTHO"}, {54, 224, 46, L_WHITE, BOLD, "PLUS"}, {110, 240, 40, L_BLACK, BOLD, "%i"}, {160, 240, 22, L_BLACK, 0, "%K"} } },
    /* Verita: movie film like Vision3, in red */
    [31] = { L_DARK, { {-EDGE, -118, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_C1, SOLID} },
        { {-164, 240, 34, L_WHITE, ITALIC, "5206 135-36"}, {-78, 240, 40, L_WHITE, 0, "KODAK"}, {-14, 240, 70, L_C1, BOLD, "VERITA"}, {62, 240, 60, L_WHITE, BOLD, "%iD"}, {122, 240, 20, L_LIGHT, 0, "COLOR NEGATIVE FILM  ECN-2"}, {14, 38, 26, L_WHITE, 0, "ECN-2"} } },
    /* ColorPlus: orange and black, thin black lines */
    [32] = { L_C1, { {-EDGE, -138, 0, 256, L_BLACK, SOLID}, {134, 140, 0, 256, L_BLACK, SOLID}, {150, 156, 0, 256, L_BLACK, SOLID}, {166, 172, 0, 256, L_BLACK, SOLID} },
        { {-168, 240, 40, L_WHITE, BOLD, "%i  36 EXP"}, {-100, 240, 34, L_BLACK, BOLD, "35mm Film"}, {-56, 240, 34, L_BLACK, BOLD, "for Color Prints"}, {8, 240, 58, L_C2, BOLD, "ColorPlus"}, {92, 240, 74, L_BLACK, BOLD, "%i"}, {92, 116, 40, L_BLACK, 0, "Kodak"} } },
    /* CineStill 400D: the 800T's sister for daylight */
    [33] = { L_BLACK, { {-222, -172, 0, 256, L_C1, DASHES}, {104, EDGE, 0, 256, L_C2, SOLID} },
        { {-28, 240, 78, L_C1, ITALIC | BOLD, "%iDynamic"}, {-132, 240, 22, L_WHITE, 0, "PUSH EI-1 EI-2 EI-3"}, {40, 240, 18, L_WHITE, 0, "Xpro C-41"}, {70, 240, 18, L_WHITE, 0, "color film for any light"}, {144, 240, 50, L_WHITE, 0, "CineStill"} } },
    /* Vista: red, white around the corner, an orange line */
    [34] = { L_C1, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {-112, -98, 0, 256, L_C2, SOLID}, {74, 88, 0, 256, L_C2, SOLID} },
        { {-158, 240, 42, L_C1, BOLD, "AGFA"}, {-158, 120, 26, L_BLACK, 0, "36  DX"}, {-14, 240, 88, L_WHITE, ITALIC | BOLD, "VISTA"}, {-14, 84, 60, L_C2, BOLD, "%i"}, {52, 240, 20, L_WHITE, 0, "FOR COLOR PRINTS  C-41"}, {134, 240, 44, L_WHITE, 0, "AgfaColor"} } },
    /* Pan F Plus: white, an orange side, a checkered box */
    [35] = { L_WHITE, { {-EDGE, -160, 0, 256, L_C1, SOLID}, {24, 84, 62, 244, L_BLACK, CHECKERS}, {24, 84, 88, 218, L_BLACK, SOLID} },
        { {-106, 240, 70, L_BLACK, BOLD, "ILFORD"}, {-22, 240, 72, L_C1, BOLD, "PAN F"}, {54, 212, 46, L_WHITE, BOLD, "PLUS"}, {110, 240, 40, L_BLACK, BOLD, "%i"}, {160, 240, 22, L_BLACK, 0, "%K"} } },
    /* Superia 1600: white, green, and a violet line for the night */
    [36] = { L_C1, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {50, 64, 0, 256, L_C2, SOLID}, {-190, -138, 14, 50, L_C2, SOLID} },
        { {-164, 240, 40, L_BLACK, ITALIC, "36 CU135"}, {-164, 45, 26, L_WHITE, ITALIC, "DX"}, {-62, 240, 52, L_WHITE, BOLD, "SUPERIA"}, {10, 240, 70, L_BLACK, ITALIC | BOLD, "%i"}, {94, 240, 20, L_WHITE, 0, "FOR COLOR PRINTS"}, {134, 240, 28, L_WHITE, 0, "FUJICOLOR"} } },
    /* Kodachrome 200: yellow, the name on a wide red band */
    [37] = { L_C2, { {-46, 58, 0, 256, L_C1, SOLID}, {-EDGE, -176, 0, 256, L_C1, SOLID} },
        { {-138, 240, 54, L_BLACK, BOLD, "Kodak"}, {-74, 240, 20, L_BLACK, 0, "COLOR SLIDE FILM  PROCESS K-14M"}, {6, 240, 66, L_WHITE, BOLD, "Kodachrome"}, {106, 240, 78, L_BLACK, BOLD, "%i"}, {106, 122, 32, L_BLACK, 0, "KL 135-36"} } },
    /* Neopan 1600: black and white, a green edge, the speed in red */
    [38] = { L_BLACK, { {-EDGE, -118, 0, 256, L_C1, SOLID}, {40, 156, 0, 256, L_WHITE, SOLID}, {156, 170, 0, 256, L_C2, SOLID} },
        { {-164, 240, 34, L_WHITE, ITALIC, "36  135"}, {-82, 240, 34, L_WHITE, 0, "FUJIFILM"}, {-18, 240, 70, L_WHITE, BOLD, "NEOPAN"}, {84, 240, 72, L_C2, ITALIC | BOLD, "%i"}, {138, 240, 20, L_BLACK, 0, "%K"} } },
    /* Lomography: pink, with blue and yellow */
    [39] = { L_C1, { {-EDGE, -118, 0, 256, L_C2, SOLID}, {-118, -96, 0, 256, L_C3, SOLID}, {116, EDGE, 0, 256, L_C3, SOLID}, {150, 210, 0, 256, L_C2, STRIPES} },
        { {-162, 240, 32, L_WHITE, 0, "36 EXP  C-41"}, {-54, 240, 48, L_WHITE, BOLD, "Lomography"}, {22, 240, 92, L_WHITE, BOLD, "%i"}, {94, 240, 24, L_WHITE, 0, "%K"} } },
};

/* What a label says: %W the large words, %M the maker, %K the kind, and %i
 * the speed anywhere in the text. */
int can_text(const film_card *f, const char *s, char *t, int room)
{
    static const char *const kind[] = { "COLOR NEGATIVE FILM", "COLOR REVERSAL FILM", "BLACK & WHITE FILM", "MOTION PICTURE FILM" };
    int n = 0;
    t[0] = 0;
    if (s[0] == '%' && !s[2] && s[1] != 'i') return put(t, room, "%s", s[1] == 'W' ? f->words[0] ? f->words : f->name : s[1] == 'M' ? f->maker : kind[f->kind & 3]);
    for (; *s; s++) {
        if (*s != '%') n += put(t + n, room - n, "%c", *s);
        else if (s++, f->iso) n += put(t + n, room - n, "%d", f->iso);
        else return t[0] = 0;
    }
    return n;
}

/* What is printed there: an L_. a may be any angle. */
int can_ink(const can_label *l, int a, int v)
{
    int i, ink = l->base, d, e;
    a = ((a + 512) & 1023) - 512;
    for (i = 0; i < CAN_BANDS; i++) {
        const can_band *b = &l->band[i];
        if (a < b->from || a >= b->to || v < b->top || v >= b->end) continue;
        d = a - b->from; e = v - b->top;
        switch (b->is) {
        case CHECKERS: if ((d * 3 / (b->to - b->from) ^ e / 11) & 1) continue; break;
        case DASHES:   if ((e + d / 6) % 20 > 11) continue; break;
        case STRIPES:  if (((d * 3 + v * 2) & 63) < 30) continue; break;
        case TRIANGLE: if (abs_(2 * d - (b->to - b->from)) * (b->end - b->top) > (b->to - b->from) * e) continue; break;
        case ROUND:    d = (2 * d - (b->to - b->from)) * 64 / (b->to - b->from); e = (2 * e - (b->end - b->top)) * 64 / (b->end - b->top);
                       if (d * d + e * e > 4096) continue;
                       break;
        }
        ink = b->ink;
    }
    /* on the back: the silver squares that tell a camera the speed */
    if (a >= 360 && a < 488 && v >= 40 && v < 216) {
        d = (a - 360) >> 6; e = (v - 40) / 30;
        ink = ((a - 360) & 63) < 4 || (v - 40) % 30 < 2 || !(0x2D9 >> (d + e * 2) & 1) ? L_BLACK : L_LIGHT;
    }
    return ink;
}

/* Which bands there are at a, as a number: the same number, the same column.
 * 0: something there has a pattern. */
static int same_ink(const can_label *l, int a)
{
    int i, n = 1;
    a = ((a + 512) & 1023) - 512;
    for (i = 0; i < CAN_BANDS; i++) if (a >= l->band[i].from && a < l->band[i].to) { if (l->band[i].is != SOLID) return 0; n |= 2 << i; }
    return a >= 360 && a < 488 ? 0 : n;
}

static int bright(const uint8_t *c) { return (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000; }

/* The color of letters that have to be read on the film's own color. */
int can_real_ink(const film_card *f, int ink)
{
    if (ink == L_TEXT || ink == L_TEXT2) return bright(ink == L_TEXT ? f->accent : f->accent2) > 110 ? L_BLACK : L_WHITE;
    return ink;
}

/* ------------------------------------------------------------- colors */

/* The palette's place for each ink, and a darker one, or BLACK. */
typedef struct { uint8_t is[L_REAL], dark[L_REAL]; } inks;
static const can_label *label_of(const film_card *f) { return &labels[f->label < FB_LABELS ? f->label : 0]; }

static const uint8_t places[] = { SKY, NAVY, MOSS, GREEN, RED, EMBER, SKIN, BROWN };
static struct { uint8_t rgb[3]; uint32_t used; } has[COUNT(places)];
static uint32_t drawing;

/* Where in the palette this color is now. A color keeps its place from one
 * drawing to the next, or it would flicker while the shelf moves. */
static int place_for(const uint8_t *c, int must)
{
    int i, best = -1, near = 1 << 30, at = BLACK;
    if (!memcmp(c, accent_is, 3)) return ACCENT;
    for (i = 0; i < COUNT(places); i++) if (has[i].used && !memcmp(has[i].rgb, c, 3)) { best = i; break; }
    if (best < 0) for (i = 0; i < COUNT(places); i++) if (has[i].used != drawing && (best < 0 || has[i].used < has[best].used)) best = i;
    if (best < 0) {
        if (!must) return BLACK;
        for (i = 0; i < COUNT(places); i++) {
            int r = has[i].rgb[0] - c[0], g = has[i].rgb[1] - c[1], b = has[i].rgb[2] - c[2], d = r * r + g * g + b * b;
            if (d < near) { near = d; at = places[i]; }
        }
        return at;
    }
    memcpy(has[best].rgb, c, 3); has[best].used = drawing;
    d_color(places[best], c);
    return places[best];
}

static int darker(const uint8_t *c)
{
    uint8_t d[3]; int i;
    for (i = 0; i < 3; i++) d[i] = (uint8_t)(c[i] * 2 / 5);
    return place_for(d, 0);
}

static int uses(const can_label *l, int ink)
{
    int i;
    for (i = 0; i < CAN_BANDS; i++) if (l->band[i].ink == ink && l->band[i].end) return 1;
    for (i = 0; i < CAN_WORDS; i++) if (l->words[i].ink == ink && l->words[i].say) return 1;
    return l->base == ink;
}

/* Keeps places for the colors of this one, before others take them. */
static void colors_of(const film_card *f, inks *k)
{
    const uint8_t *c[3]; int i;
    c[0] = f->accent; c[1] = f->accent2; c[2] = f->accent3;
    for (i = 0; i < 3; i++) if (uses(label_of(f), L_C1 + i)) k->is[L_C1 + i] = (uint8_t)place_for(c[i], 1);
}

/* A screen begins, with this film's color as its own: every other place may
 * be given away again. */
void can_begin(const film_card *f) { drawing++; if (f) { d_accent(f->accent); can_colors(f); } }
void can_colors(const film_card *f) { inks k; colors_of(f, &k); }

/* ------------------------------------------------------------- shapes */

static const uint8_t dots[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
static const uint8_t grays[6] = { BLACK, COAL, SLATE, GRAY, MIST, WHITE };
static const int16_t light_of[6] = { 0, 22, 70, 140, 200, 256 };

/* The root of 1 - x * x, for x in 64ths, in 256ths. */
static int root(int x)
{
    static const uint16_t r[65] = {
        256, 255, 255, 255, 255, 255, 254, 254, 253, 253, 252, 252, 251, 250, 249, 248,
        247, 246, 245, 244, 243, 241, 240, 238, 237, 235, 233, 232, 230, 228, 226, 223,
        221, 219, 216, 214, 211, 208, 205, 202, 199, 196, 193, 189, 185, 182, 177, 173,
        169, 164, 159, 154, 149, 143, 137, 130, 123, 116, 108, 99, 89, 77, 63, 45,
        0 };
    return r[x < 0 ? -x : x];
}

/* The angle whose sine is x: x in 1024ths, the angle in 16ths of a 256th of a
 * quarter turn. */
static int angle(int x)
{
    static const uint16_t a[34] = { 0, 81, 163, 245, 327, 409, 492, 575, 659, 743, 828, 915, 1002, 1090, 1180, 1271, 1365,
        1461, 1559, 1660, 1764, 1873, 1986, 2104, 2229, 2361, 2503, 2657, 2828, 3022, 3254, 3561, 4096, 4096 };
    int p = x < 0 ? -x : x, v;
    if (p > 1023) p = 1023;
    v = a[p >> 5] + (a[(p >> 5) + 1] - a[p >> 5]) * (p & 31) / 32;
    return x < 0 ? -v : v;
}

/* Light, 0..256, as a dot of gray. */
static int gray(int v, int x, int y)
{
    int i = 0;
    while (i < 4 && v >= light_of[i + 1]) i++;
    return grays[i + ((v - light_of[i]) * 16 > dots[(y & 3) * 4 + (x >> 1 & 3)] * (light_of[i + 1] - light_of[i]))];
}

/* How glossy black plastic looks around a cylinder. */
static int shine(int nx)
{
    static const uint8_t t[18] = { 60, 26, 30, 58, 118, 150, 84, 50, 38, 32, 28, 28, 36, 62, 48, 26, 40, 40 };
    int p = nx + 64;
    p = p < 0 ? 0 : p > 127 ? 127 : p;
    return t[p >> 3] + (t[(p >> 3) + 1] - t[p >> 3]) * (p & 7) / 8;
}

/* Part of a column in one light. */
static void column(int x, int from, int to, int v, int i)
{
    uint8_t dot[4]; int k;
    for (k = 0; k < 4; k++) dot[k] = (uint8_t)gray(v, i, k);
    d_column(x, from, to - from, NULL, dot);
}

/* The four dots of one ink that take turns down a column. */
static void shaded(const inks *k, int ink, int lit, int sheen, int i, uint8_t *dot)
{
    int y;
    for (y = 0; y < 4; y++) {
        int s = dots[y * 4 + (i >> 1 & 3)], c;
        switch (ink) {
        case L_WHITE: c = gray(lit, i, y); break;
        case L_LIGHT: c = gray(lit * 3 / 4, i, y); break;
        case L_DARK:  c = gray(20 + lit * 7 / 32, i, y); break;
        case L_BLACK: c = gray(4 + (lit > 120 ? (lit - 120) / 7 : 0), i, y); break;
        default:
            if (k->dark[ink] == BLACK) c = lit * 16 / 180 > s ? k->is[ink] : BLACK;
            else c = lit < 50 && lit * 16 / 50 <= s ? BLACK : (lit - 50) * 16 / 120 > s ? k->is[ink] : k->dark[ink];
        }
        if (sheen && ink == L_BLACK) c = gray(sheen * 12, i, y);
        else if (sheen && ink == L_DARK) c = gray(80 + sheen * 10, i, y);
        else if (sheen * 3 / 2 > s + (ink == L_WHITE || ink == L_LIGHT ? 3 : 7)) c = WHITE;
        dot[y] = (uint8_t)c;
    }
}

int can_width(int h) { return h * 9 / 8; }
int can_lip(int h) { return can_width(h) * 14 / 100; }

/* ------------------------------------------------------------ letters */

typedef struct { char t[48]; int from, to; /* columns' angles, in 16ths */ int base, size, step /* rows to a letter's unit, 12.20 */, low /* v where it begins */; uint8_t ink, how; } line;

static const uint8_t *letter(int c) { int i = c - 32; return i < 0 || i > 94 || letter_at[i] == 65535 ? NULL : letter_lines + letter_at[i]; }
int can_letters(const char *s) { int n = 0; for (; *s; s++) { const uint8_t *g = letter(*s); n += g ? g[0] : 22; } return n; }

/* The part of a line of words that crosses a column: adds how much of each
 * row it covers, 8 for all of it. y: the height on the letters, 16ths. */
static void across(const line *l, int y, int start, int16_t *cover, int tall)
{
    const char *s = l->t; int pen = l->how & ITALIC ? y * 13 / 64 : 0, lines, n, i, full;
    y += 32 * 16; full = y >> 4;
    for (; *s; s++) {
        const uint8_t *g = letter(*s); int x[16], found = 0;
        if (!g) { pen += 22 * 16; continue; }
        n = *g++; lines = *g++;
        for (; lines--; ) {
            int k = *g++, was = g[2 * k - 1] <= full;
            const uint8_t *p = g + 2 * k - 2, *end = g + 2 * k;
            for (; g < end; p = g, g += 2) {
                if ((g[1] <= full) == was) continue;
                was = !was;
                if (found < 16) {
                    int c = p[0] * 16 + (y - p[1] * 16) * (g[0] - p[0]) / (g[1] - p[1]);
                    for (i = found++; i > 0 && x[i - 1] > c; i--) x[i] = x[i - 1];
                    x[i] = c;
                }
            }
        }
        for (i = 0; i + 1 < found; i += 2) {
            int fat = l->how & BOLD ? 20 : 0;
            int hi = start - (((pen + x[i] - fat) >> 2) * (l->step >> 6) >> 13), lo = start - (((pen + x[i + 1] + fat) >> 2) * (l->step >> 6) >> 13), r;   /* rows in 8ths */
            if (lo < 0) lo = 0;
            if (hi > tall * 8) hi = tall * 8;
            for (r = lo >> 3; r * 8 < hi; r++) cover[r] = (int16_t)(cover[r] + MIN(hi, r * 8 + 8) - MAX(lo, r * 8));
        }
        pen += n * 16;
    }
}

/* How large a line of words becomes. The page and the camera ask the same.
 * around: half the cylinder's width; tall: the label's height, both in the
 * same dots. Returns how much narrower the letters are, in 256ths. */
int can_fit(const can_words *w, const char *t, int around, int tall, int *size)
{
    int letters = MAX(can_letters(t), 1), room = tall * (w->low - 8) / 256 * 100 / letters, s, k;
    *size = w->size;
    for (;;) {
        s = *size * around * 201 / 32768;       /* a capital, in dots */
        k = room * 256 / MAX(s, 1);
        if (k >= 170 || *size < 12) return MIN(k, 256);
        *size -= 2;
    }
}

/* ------------------------------------------------------- the cartridge */

/* h: rows, caps and knob included. turn: 256 is a quarter. out: how much film
 * hangs out on the right, in dots. Returns the x where the film begins. */
int d_can(int x, int y, int h, const film_card *f, int turn, int out)
{
    int w = can_width(h), in = w * 3 / 100, r = w / 2 - in, i, k, knob = h * 6 / 100, cap = MAX(h * 6 / 100, 1), dip = h * 4 / 100, lip = can_lip(h);
    int top = y + knob, tall = h - 1 - knob - 3 * dip - 2 * cap, side = x + w - in, n = 0, y0;
    const can_label *l = label_of(f);
    static uint8_t what[H], down[H]; int printed = 0, needs, looks_at = h > 120 ? 2 : 1; static int16_t cover[H + 1]; static line words[CAN_WORDS]; inks ink; uint8_t dot[L_REAL][4], ldot[L_REAL][4];

    memset(&ink, 0, sizeof ink);
    colors_of(f, &ink);
    for (needs = 1 << l->base | 1 << L_BLACK | 1 << L_LIGHT, i = 0; i < CAN_BANDS; i++) needs |= 1 << l->band[i].ink;
    ink.dark[L_C1] = (uint8_t)(uses(l, L_C1) ? darker(f->accent) : 0);
    ink.dark[L_C2] = (uint8_t)(uses(l, L_C2) ? darker(f->accent2) : 0);

    for (i = 0; i < CAN_WORDS && l->words[i].say; i++) {
        const can_words *q = &l->words[i]; line *o = &words[n]; int narrow, size;
        if (!can_text(f, q->say, o->t, sizeof o->t)) continue;
        narrow = can_fit(q, o->t, r * 4, tall * 9, &size);
        if (size * r < 32 * 79) continue;                       /* too small to read */
        o->size = size; o->base = (q->a + size / 2) * 16; o->from = (q->a - size / 2 - size * 5 / 100 - 1) * 16; o->to = o->base + size * 5;
        o->step = size * r * narrow / 10 * 286 / 256;
        o->low = q->low; o->ink = (uint8_t)can_real_ink(f, q->ink); o->how = q->how; needs |= 256 << o->ink; n++;
    }

    /* the slot's lip is as wide as the label's paper is folded there, and the film */
    y0 = top + dip + cap + dip / 2;
    if (out > 0) d_film(side + lip, y0 + h * 2 / 100, out, tall - h * 4 / 100, tall * 58 / 100, f->kind);
    for (k = 0; k < tall && k < H; k++) { down[k] = (uint8_t)(k * 256 / tall); what[k] = (uint8_t)can_ink(l, 250 + turn, down[k]); }
    for (i = 0; i < lip; i++) {
        int lit = i < 3 ? 20 : 150 - i * 90 / lip;
        for (k = 0; k < L_REAL; k++) shaded(&ink, k, lit, 0, i, dot[k]);
        if (i == lip - 1) for (k = 0; k < 4; k++) dot[L_BLACK][k] = dot[L_DARK][k] = SLATE;
        d_column(side + i - 1, y0, tall, what, dot[0]);
    }

    for (i = 0; i < w; i++) {
        int nx = (2 * i + 1 - w) * 64 / w, c = root(nx), sag = (c * dip + 128) >> 8;
        int b = i - in, bx, a, lit, sheen, m;
        if (x + i < 0 || x + i >= W) continue;
        /* the knob on top, and the lid seen a little from above */
        if (nx > -19 && nx < 19) column(x + i, y, top + dip, shine(nx * 3) + 14, i);
        k = nx > -19 && nx < 19 ? top + dip : top + dip - sag;
        column(x + i, k, top + dip + sag, 30 + (40 - nx) / 5, i);
        column(x + i, k, k + 1, 90 - nx / 2, i);
        d_dot(x + i, top + dip + sag, gray(110 - nx, i, 0));    /* the rim catches the light */
        y0 = top + dip + sag;
        column(x + i, y0 + 1, y0 + cap, shine(nx), i);
        column(x + i, y0 + cap + tall, y0 + 2 * cap + tall, shine(nx) * 3 / 4, i);
        d_dot(x + i, y0 + cap + tall, gray(70 - nx / 2, i, 1));
        if (b < 0 || b >= 2 * r) continue;

        y0 += cap;
        bx = (2 * b + 1 - 2 * r) * 512 / r; nx = bx / 16;
        a = angle(bx); c = root(nx);
        lit = (c * 215 - nx * 4 * 110) >> 8;                    /* the light is on the left, in front */
        lit = lit < 0 ? 0 : lit > 256 ? 256 : lit;
        sheen = nx > -44 && nx < -24 ? 10 - (nx < -34 ? -34 - nx : nx + 34) : 0;
        for (k = 0; k < L_REAL; k++) { if (needs & 1 << k) shaded(&ink, k, lit, sheen, b, dot[k]); if (needs & 256 << k) shaded(&ink, k, 90 + lit * 5 / 8, 0, b, ldot[k]); }    /* letters have to be read in the shade, too */
        if (b < 2) for (k = 0; k < 4; k++) dot[L_BLACK][k] = SLATE;
        k = same_ink(l, (a >> 4) + turn);
        if (!k || k != printed) for (m = 0; m < tall; m++) what[m] = (uint8_t)can_ink(l, (a >> 4) + turn, down[m]);
        printed = k;
        d_dot(x + i, y0, BLACK);                                /* the cap's shadow */
        d_column(x + i, y0 + 1, tall - 1, what + 1, dot[0]);

        for (m = 0; m < n; m++) {
            const line *o = &words[m]; int part, at = a + turn * 16;
            at = ((at + 8192) & 16383) - 8192;
            if (at < o->from || at > o->to) continue;
            memset(cover, 0, (size_t)(tall + 1) * 2);
            for (part = 0; part < looks_at; part++) {           /* two looks at each column, so that edges are smooth; one if it is small */
                int here = looks_at == 1 ? at : angle(bx + (part ? 256 : -256) / r) - a + at;
                across(o, (o->base - here) * 100 / o->size, tall * o->low / 32, cover, tall);
            }
            for (k = 1; k < tall; k++) if (cover[k] * 2 > 2 * looks_at) d_blend(x + i, y0 + k, ldot[o->ink][(y0 + k) & 3], cover[k] * 2 > 13 * looks_at ? 3 : cover[k] * 2 > 7 * looks_at ? 2 : 1);
        }
    }
    return side + lip;
}

/* The film itself, flat: the orange mask of a negative, or gray. */
int can_base(int kind)
{
    static const uint8_t mask[3] = { 84, 42, 22 };
    int c = kind == FB_NEGATIVE || kind == FB_CINE ? place_for(mask, 0) : BLACK;
    return c == BLACK ? COAL : c;
}

/* The loose end of a film: full height, then cut to a tongue. */
void d_film(int x, int y, int w, int h, int tongue, int kind)
{
    static const uint8_t brown[3] = { 158, 78, 38 };
    int i, k, cut = MAX(w - h * 3 / 2, w * 45 / 100), c = kind == FB_NEGATIVE || kind == FB_CINE ? place_for(brown, 0) : BLACK, dark = c == BLACK ? BLACK : darker(brown);
    if (x + w > W) w = W - x;
    for (i = 0; i < w; i++) {
        int low = i < cut ? h : i < cut + 18 ? h - (h - tongue) * (i - cut) / 18 : tongue, hole = i % 18, edge = MAX(h / 14, 2);
        int lit = 130 - i * 50 / MAX(w, 1) + (i < 24 ? 0 : i < 44 ? (i - 24) * 4 : i < 64 ? (64 - i) * 4 : 0);
        uint8_t dot[4];
        for (k = 0; k < 4; k++) {
            int s = dots[k * 4 + (i >> 1 & 3)];
            dot[k] = (uint8_t)(c != BLACK ? (lit - 60) * 16 / 140 > s ? c : dark : gray(kind == FB_BW ? lit * 2 / 3 : 30, i, k));
        }
        d_column(x + i, y, low, NULL, dot);
        if (hole >= 6 && hole < 14) { d_box(x + i, y + 2, 1, edge, BLACK); if (i < cut) d_box(x + i, y + h - 2 - edge, 1, edge, BLACK); }
        d_dot(x + i, y, c != BLACK ? c : SLATE);
    }
}

/* For lists and beside photographs, where only one color is to be had: the
 * label's body in black, white or that color, with a band of it. */
void d_can_small(int x, int y, int h, int color, int label)
{
    const can_label *l = &labels[label < FB_LABELS ? label : 0]; int w = can_width(h), i, k, base = l->base;
    for (i = 0; i < w; i++) {
        int nx = (2 * i + 1 - w) * 64 / w, c = root(nx), lit = (c * 200 - nx * 480) / 256;
        for (k = 0; k < h; k++) {
            if (k < h / 8) { if (nx > -22 && nx < 22) d_dot(x + i, y + k, SLATE); }
            else if (k < h / 4 || k >= h - h / 8 - 1) d_dot(x + i, y + k, gray(shine(nx) + 20, i, k));
            else {
                int v = (k - h / 4) * 256 / MAX(h - h / 4 - h / 8 - 1, 1), ink = can_ink(l, angle(nx * 16) >> 4, v), s = dots[(k & 3) * 4 + (i >> 1 & 3)];
                if (label == 22 && nx > -20 && nx < 4 && v > 110) ink = L_C1;    /* its name is all the color it has */
                if (ink == L_C2 || ink == L_C3) ink = base == L_C1 ? L_WHITE : L_C1;
                d_dot(x + i, y + k, nx > -38 && nx < -28 ? base == L_BLACK && ink == L_BLACK ? GRAY : WHITE : ink == L_C1 ? lit * 16 / 90 > s ? color : BLACK
                      : gray(ink == L_BLACK ? 30 : ink == L_DARK ? 60 : MAX(lit, 0) * 5 / 4 * (ink == L_LIGHT ? 3 : 4) / 4, i, k));
            }
        }
    }
    d_box(x + w, y + h / 4 + 1, MAX(w / 9, 2), h - h / 4 - h / 8 - 3, base == L_WHITE || base == L_LIGHT ? GRAY : SLATE);
}

#ifdef FB_WEB
/* For the Film Lab: a label rolled out flat, once around, as red, green, blue
 * and 255. The left edge is the back of the cartridge, the middle its front. */
void can_flat(const film_card *f, uint8_t *px, int wide, int tall)
{
    static const uint8_t plain[4][3] = { { 246, 244, 238 }, { 205, 205, 203 }, { 62, 62, 65 }, { 17, 17, 19 } };
    static int16_t cover[2048]; static line words[CAN_WORDS]; const can_label *l = label_of(f); int i, m, k, c, x, n = 0;
    if (tall > 2000) return;
    for (i = 0; i < CAN_WORDS && l->words[i].say; i++) {
        const can_words *q = &l->words[i]; line *o = &words[n]; int narrow, size;
        if (!can_text(f, q->say, o->t, sizeof o->t)) continue;
        narrow = can_fit(q, o->t, 1000, 2976, &size);           /* a cartridge as wide as it is on the camera */
        o->size = size; o->base = (q->a + size / 2) * 16; o->from = (q->a - size / 2 - size * 6 / 100 - 1) * 16; o->to = o->base + size * 5;
        o->step = (int)((int64_t)size * narrow * tall * 27 / 320);
        o->low = q->low; o->ink = (uint8_t)can_real_ink(f, q->ink); o->how = q->how; n++;
    }
    for (x = 0; x < wide; x++) {
        for (k = 0; k < tall; k++) {
            int sum[3] = { 0, 0, 0 }, s; uint8_t *p = px + (k * wide + x) * 4;
            for (s = 0; s < 4; s++) {                           /* four looks a dot, so that edges are smooth */
                int ink = can_ink(l, (x * 2 + (s & 1)) * 512 / wide - 512, (k * 2 + (s >> 1)) * 128 / tall);
                const uint8_t *rgb = ink == L_C1 ? f->accent : ink == L_C2 ? f->accent2 : ink == L_C3 ? f->accent3 : plain[ink & 3];
                for (c = 0; c < 3; c++) sum[c] += rgb[c];
            }
            for (c = 0; c < 3; c++) p[c] = (uint8_t)(sum[c] >> 2);
            p[3] = 255;
        }
        for (m = 0; m < n; m++) {
            const line *o = &words[m]; const uint8_t *rgb = o->ink == L_C1 ? f->accent : o->ink == L_C2 ? f->accent2 : o->ink == L_C3 ? f->accent3 : plain[o->ink & 3];
            memset(cover, 0, (size_t)(tall + 1) * 2);
            for (i = 0; i < 4; i++) {
                int here = ((x * 4 + i) * 4096 + 2048) / wide - 8192;
                if (here >= o->from && here <= o->to) across(o, (o->base - here) * 100 / o->size, tall * o->low / 32, cover, tall);
            }
            for (k = 0; k < tall; k++) if (cover[k]) {
                uint8_t *p = px + (k * wide + x) * 4; int a = MIN(cover[k], 32);
                for (c = 0; c < 3; c++) p[c] = (uint8_t)((p[c] * (32 - a) + rgb[c] * a) >> 5);
            }
        }
    }
}
#endif
