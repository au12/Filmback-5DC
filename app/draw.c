/*
 * draw.c - letters, boxes and pictures.
 *
 * Everything is drawn on a page in memory and then copied to Canon's overlay
 * in one go: 720 x 240 dots, 16 colors, two dots to a byte with the left
 * one in the low half. The back screen shows them 2.25 times taller than
 * wide, so 9 dots across are as much as 4 down.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

static uint8_t page[H][W / 2] __attribute__((aligned(32)));
static uint32_t palette[16];
static int      borrowed;               /* those are the start picture's  */
static uint8_t  mix[16][16][2];         /* what lies between two colors, a third and two thirds of the way */

/* ------------------------------------------------------------- colors */

static int part(uint32_t w, int k)      /* brightness, and U and V as signed numbers */
{
    return k == 0 ? (int)(w >> 16 & 255) : k == 1 ? (int8_t)(w >> 8) : (int8_t)w;
}

static void mix_with(int a)
{
    int b, k, i, c;
    for (b = 0; b < 16; b++) for (k = 0; k < 2; k++) {
        int want[3], best = 1 << 30, at = b;
        for (c = 0; c < 3; c++) want[c] = (part(palette[a], c) * (2 - k) + part(palette[b], c) * (k + 1)) / 3;
        for (i = 0; i < 16; i++) {      /* one of the two, or a gray: the others may be something else in a moment */
            if (i > WHITE && i != a && i != b && !borrowed) continue;
            int d0 = part(palette[i], 0) - want[0], d1 = part(palette[i], 1) - want[1], d2 = part(palette[i], 2) - want[2];
            int e = d0 * d0 + (borrowed ? 12 : 2) * (d1 * d1 + d2 * d2);       /* a photo's colors: rather too dark than green */
            if (e < best) { best = e; at = i; }
        }
        mix[a][b][k] = (uint8_t)at;
        mix[b][a][1 - k] = (uint8_t)at;
    }
}

/* The usual colors, but whatever ACCENT is at the moment. */
static void colors(void)
{
    int i; uint32_t is;
    if (!palette[0] || borrowed) {
        borrowed = 0;
        memcpy(palette, look_palette, sizeof palette);
        for (i = 0; i < 16; i++) mix_with(i);
        return;
    }
    for (is = 0, i = 0; i < 16; i++) if (i != ACCENT && palette[i] != look_palette[i]) { palette[i] = look_palette[i]; is |= 1u << i; }
    for (i = 0; i < 16; i++) if (is >> i & 1) mix_with(i);
}

/* Another color in one place of the palette, until the next d_clear(). */
void d_color(int place, const uint8_t rgb[3])
{
    int r = rgb[0], g = rgb[1], b = rgb[2], y, u, v; uint32_t w;
    y = (299 * r + 587 * g + 114 * b) / 1000;
    u = (b - y) * 564 * 224 / 255000; v = (r - y) * 713 * 224 / 255000;
    w = 3u << 24 | (uint32_t)(16 + y * 219 / 255) << 16 | (uint32_t)(u & 255) << 8 | (uint32_t)(v & 255);
    if (w == palette[place]) return;
    palette[place] = w;
    mix_with(place);
}

static const uint8_t usual_accent[3] = { 250, 176, 40 };
uint8_t accent_is[3];
void d_accent(const uint8_t rgb[3])
{
    int i, l = (299 * rgb[0] + 587 * rgb[1] + 114 * rgb[2]) / 1000, up = l < 100 ? (100 - l) * 256 / (255 - l) : 0;
    for (i = 0; i < 3; i++) accent_is[i] = (uint8_t)(rgb[i] + (255 - rgb[i]) * up / 256);
    d_color(ACCENT, accent_is);
}

/* ------------------------------------------------------- dots and boxes */

static void dot(int x, int y, int c)
{
    uint8_t *p = &page[y][x >> 1];
    *p = (uint8_t)(x & 1 ? (*p & 0x0F) | c << 4 : (*p & 0xF0) | c);
}

static int dot_at(int x, int y) { uint8_t v = page[y][x >> 1]; return x & 1 ? v >> 4 : v & 15; }

void d_dot(int x, int y, int c) { if ((unsigned)x < W && (unsigned)y < H) dot(x, y, c); }

void d_blend(int x, int y, int c, int much)
{
    if ((unsigned)x < W && (unsigned)y < H) dot(x, y, much > 2 ? c : mix[dot_at(x, y)][c][much - 1]);
}

/* n dots downwards. dot: four colors that take turns, by the row; what: which
 * four of them each dot takes, or NULL. */
void d_column(int x, int y, int n, const uint8_t *what, const uint8_t *dot)
{
    uint8_t *p; int keep = x & 1 ? 0x0F : 0xF0, up = x & 1 ? 4 : 0;
    if ((unsigned)x >= W) return;
    if (y < 0) { n += y; if (what) what -= y; y = 0; }
    if (y + n > H) n = H - y;
    p = &page[0][0] + y * (W / 2) + (x >> 1);
    if (what) for (; n > 0; n--, y++, p += W / 2) *p = (uint8_t)((*p & keep) | dot[*what++ * 4 + (y & 3)] << up);
    else for (; n > 0; n--, y++, p += W / 2) *p = (uint8_t)((*p & keep) | dot[y & 3] << up);
}

void d_clear(int c) { colors(); memcpy(accent_is, usual_accent, 3); memset(page, c * 0x11, sizeof page); }

static void row(int x, int y, int w, int c)
{
    if (y < 0 || y >= H) return;
    if (x < 0) { w += x; x = 0; }
    if (x + w > W) w = W - x;
    if (w <= 0) return;
    if (x & 1) { dot(x, y, c); x++; w--; }
    if (w > 1) memset(&page[y][x >> 1], c * 0x11, (size_t)(w >> 1));
    if (w & 1) dot(x + w - 1, y, c);
}

void d_box(int x, int y, int w, int h, int c) { for (; h > 0; h--) row(x, y++, w, c); }

void d_round(int x, int y, int w, int h, int r, int c)
{
    int i;
    for (i = 0; i < h; i++) {
        int k = i < r ? r - 1 - i : i >= h - r ? i - (h - r) : -1, in = 0;
        if (k >= 0) {                   /* k rows from where the side is straight */
            int d = (r * 2) * (r * 2) - (2 * k + 1) * (2 * k + 1), s = 0;
            while ((s + 1) * (s + 1) <= d * 16) s++;            /* the root, times four */
            in = ((r * 8 - s) * 9 + 16) / 32;                   /* halves of quarters, 2.25 wide */
        }
        row(x + in, y + i, w - 2 * in, c);
    }
}

void d_frame(int x, int y, int w, int h, int c)
{
    row(x, y, w, c); row(x, y + h - 1, w, c);
    d_box(x, y, 2, h, c); d_box(x + w - 2, y, 2, h, c);
}

/* ------------------------------------------------------------- letters */

static void stamp(const uint8_t *b, int w, int h, int x, int y, int c)
{
    int i, k, step = (w + 3) >> 2;
    for (i = 0; i < h; i++, y++, b += step) {
        if (y < 0 || y >= H) continue;
        for (k = 0; k < w; k++) {
            int v = b[k >> 2] >> (2 * (k & 3)) & 3;
            if (!v || x + k < 0 || x + k >= W) continue;
            dot(x + k, y, v == 3 ? c : mix[dot_at(x + k, y)][c][v - 1]);
        }
    }
}

static const look_glyph *glyph(int font, int ch)
{
    const look_font *f = &look_fonts[font]; int i;
    if (font == F_BIG) {
        i = ch == '/' ? 1 : ch >= '0' && ch <= '9' ? ch - '0' + 2 : 0;
        return &look_glyphs[f->first + i];
    }
    i = (ch & 255) - f->from;
    if (i < 0 || i >= f->count) i = '?' - f->from;
    return &look_glyphs[f->first + i];
}

int d_text(int x, int y, int font, int c, const char *s)
{
    int at = x * 4; const char *start = s;
    for (; *s; s++) {
        const look_glyph *g = glyph(font, *s);
        stamp(look_bits + g->at, g->w, g->h, (at >> 2) + g->left, y - g->top, c);
        at += g->adv4;
    }
    at = (at + 3) >> 2;
    if (x < 0 || at > W) {              /* a slip of ours: the tests look for this */
        static const char *told;
        if (told != start) note("text runs off the screen: %s", start);
        told = start;
    }
    return at;
}

static int width_of(int font, const char *s, int n)
{
    int at = 0;
    for (; *s && n; s++, n--) at += glyph(font, *s)->adv4;
    return (at + 3) >> 2;
}

int  d_width(int font, const char *s) { return width_of(font, s, 1000); }
/* A film's name, as large as there is room for. */
void d_name(int x, int y, int room, const char *s) { d_text(x, y, d_width(F_TITLE, s) <= room ? F_TITLE : d_width(F_HEAD, s) <= room ? F_HEAD : F_BODY, WHITE, s); }
void d_right(int x, int y, int font, int c, const char *s) { d_text(x - d_width(font, s), y, font, c, s); }
void d_center(int x, int y, int font, int c, const char *s) { d_text(x - d_width(font, s) / 2, y, font, c, s); }

int d_wrap(int x, int y, int w, int font, int c, const char *s, int lines)
{
    while (*s && lines--) {
        char l[96]; int n = 0, fit = 0;
        while (s[n] && s[n] != '\n' && n < (int)sizeof l - 1) {
            n++;
            if ((s[n] == ' ' || !s[n] || s[n] == '\n') && (width_of(font, s, n) <= w || !fit)) fit = n;
            else if (width_of(font, s, n) > w && fit) break;
        }
        if (!fit) fit = n;
        memcpy(l, s, (size_t)fit); l[fit] = 0;
        d_text(x, y, font, c, l);
        y += look_fonts[font].line;
        s += fit;
        while (*s == ' ') s++;
        if (*s == '\n') s++;
    }
    return y;
}

void d_icon(int x, int y, int icon, int c) { stamp(look_bits + look_icons[icon], ICON_W, ICON_H, x, y, c); }

/* -------------------------------------------------------- photographs */

static uint8_t photo_page[PHOTO_H][PHOTO_W / 2];
static int photo_done;                  /* rows                           */
static int16_t owed[3][PHOTO_W + 2];    /* what the row above got wrong   */

void d_photo_new(void) { photo_done = 0; memset(owed, 0, sizeof owed); }

/* What a row still owes to the dots to come, in light. */
typedef struct { int run[3], keep[3]; } debt;

static inline int one_of(const uint8_t *pairs, int i) { return pairs[i >> 1] >> (i & 1) * 4 & 15; }

/* The best of the 16 colors for a dot, and what it gets wrong spread around it. */
static inline int nearest(int y, int u, int v, debt *d, int x, int back)
{
    int rgb[3], q[3], k, best, before = back ? x + 2 : x, after = x + 1;
    u -= 128; v -= 128;
    rgb[0] = y + ((359 * v) >> 8); rgb[1] = y - ((88 * u + 183 * v) >> 8); rgb[2] = y + ((454 * u) >> 8);
    for (k = 0; k < 3; k++) {
        int l = look_tolight[rgb[k] < 0 ? 0 : rgb[k] > 255 ? 255 : rgb[k]] + ((d->run[k] + owed[k][x + 1]) >> 4);
        l = l < -160 ? -160 : l > 1183 ? 1183 : l;
        rgb[k] = l;
        q[k] = one_of(look_to15, l < 0 ? 0 : l > 1023 ? 1023 : l);
    }
    best = one_of(look_near, q[0] << 8 | q[1] << 4 | q[2]);
    for (k = 0; k < 3; k++) {           /* 7 on, 5 below, 3 below behind, 1 below ahead */
        int e = rgb[k] - look_light[best][k];
        d->run[k] = e * 7;
        owed[k][after] = (int16_t)(e * 5 + d->keep[k]);
        d->keep[k] = e;
        owed[k][before] = (int16_t)(owed[k][before] + e * 3);
    }
    return best;
}

/* One row of the proof, at twice its width. */
static void photo_row(int y)
{
    int s = (y * 2 + 1) * PROOF_H * 8 / PHOTO_H - 8, y0, y1, f, i, k, x, v, p, back = y & 1; debt owes;
    const uint8_t *a, *b, *cb, *cr;
    memset(&owes, 0, sizeof owes);
    if (s < 0) s = 0;
    y0 = s >> 4; f = s & 15; y1 = MIN(y0 + 1, PROOF_H - 1);
    a = proof + y0 * PROOF_W; b = proof + y1 * PROOF_W;
    cb = proof + PROOF_W * PROOF_H + (y0 >> 1) * (PROOF_W / 2); cr = cb + PROOF_W * PROOF_H / 4;
    for (i = 0; i < PHOTO_W; i++) {
        uint8_t *d; int best;
        x = back ? PHOTO_W - 1 - i : i;
        p = x >> 1; k = MIN(p + 1, PROOF_W - 1);
        v = x & 1 ? ((a[p] + a[k]) * (16 - f) + (b[p] + b[k]) * f + 16) >> 5 : (a[p] * (16 - f) + b[p] * f + 8) >> 4;
        best = nearest(v, cb[p >> 1], cr[p >> 1], &owes, x, back);
        d = &photo_page[y][x >> 1]; *d = (uint8_t)(x & 1 ? (*d & 0x0F) | best << 4 : (*d & 0xF0) | best);
    }
}

void d_photo_more(int rows)
{
    /* a row needs the one after it as well */
    while (photo_done < PHOTO_H && ((photo_done * 2 + 1) * PROOF_H * 8 / PHOTO_H - 8) / 16 + 2 <= rows + (rows == PROOF_H)) photo_row(photo_done++);
}

void d_photo(int x, int y)
{
    int i;
    for (i = 0; i < photo_done; i++) if (y + i >= 0 && y + i < H) memcpy(&page[y + i][x >> 1], photo_page[i], PHOTO_W / 2);
}

/* The contact sheet's, in the usual colors. */
_Static_assert(THUMB_W <= PHOTO_W, "owed[] has to hold a row");

void d_thumb_make(uint8_t *to, const uint8_t *yuv)
{
    int i, x, y;
    d_photo_new();
    for (y = 0; y < THUMB_H; y++, to += THUMB_W / 2, yuv += THUMB_W * 3) {
        debt owes;
        memset(&owes, 0, sizeof owes);
        for (i = 0; i < THUMB_W; i++) {
            int best; uint8_t *d;
            x = y & 1 ? THUMB_W - 1 - i : i;
            best = nearest(yuv[x * 3], yuv[x * 3 + 1], yuv[x * 3 + 2], &owes, x, y & 1);
            d = to + (x >> 1); *d = (uint8_t)(x & 1 ? (*d & 0x0F) | best << 4 : (*d & 0xF0) | best);
        }
    }
}

/* faint: every other dot is black. x: even. */
void d_thumb(const uint8_t *from, int x, int y, int faint)
{
    int i, k;
    for (i = 0; i < THUMB_H; i++, from += THUMB_W / 2) {
        uint8_t *to = &page[y + i][x >> 1];
        for (k = 0; k < THUMB_W / 2; k++) to[k] = (uint8_t)(faint ? from[k] & (i & 1 ? 0x0F : 0xF0) : from[k]);
    }
}

/* With its colors: only BLACK and WHITE are what they always are, until the
 * next d_clear(). */
void d_view(const viewer *v, int faint)
{
    int i, k;
    memcpy(page, v->dots, sizeof v->dots);
    if (faint) for (i = 0; i < VIEW_ROWS; i++) for (k = 0; k < W / 2; k++) page[i][k] &= i & 1 ? 0x0F : 0xF0;
    memcpy(palette, v->colors, sizeof palette);
    borrowed = 1;
    mix_with(BLACK); mix_with(WHITE);
}

/* MOSS is nothing at all, until the next d_clear(): Canon's photo layer shows. */
void d_glass(int faint)
{
    int i;
    colors();
    if (palette[MOSS] != 0x00FC0000) { palette[MOSS] = 0x00FC0000; mix_with(BLACK); mix_with(WHITE); }
    for (i = 0; i < VIEW_ROWS; i++) memset(page[i], !faint ? MOSS * 0x11 : i & 1 ? MOSS | BLACK << 4 : BLACK | MOSS << 4, sizeof page[0]);
}

/* ------------------------------------------------- the picture at the start */

/* Whatever is drawn next brings the usual colors back. */
void d_start(void)
{
    const uint8_t *p = look_start; int x, y = 0, n, c, same;
    while (y < H) {
        same = *p++;
        for (x = 0; x < W; x += n) {
            c = *p & 15; n = *p++ >> 4;
            if (!n) n = *p++ + 16;
            row(x, y, n, c);
        }
        for (y++; --same > 0 && y < H; y++) memcpy(page[y], page[y - 1], sizeof page[0]);
    }
    memcpy(palette, look_start_palette, sizeof palette);
    borrowed = 1;
}

/* ------------------------------------------------------ onto the screen */

/* The page goes past the cache, whole. Canon draws in the same place now and
 * then, so this is done again a few times a second. The colors are Canon's
 * again whenever the screen has been off. */
void d_show(int all)
{
    uint32_t to = OVERLAY, at = to & ~UNCACHED; int i, right = 1;
    static uint32_t shown[16];
    if (!DISPLAY_IS_ON || !BITMAP_READY || going_off) return;
    if ((to & 3) || at < 0x10000 || at + sizeof page > 0x02000000 || (at + sizeof page > STARTER_AT && at < MAIN_END)) return;
    for (i = 0; i < 16; i++) right &= PALETTE_COPY(i) == palette[i] && shown[i] == palette[i];
    if (!right || all) {
        BmpDDev_take();
        for (i = 0; i < 16; i++) { PALETTE_REG(i) = palette[i]; PALETTE_COPY(i) = palette[i]; shown[i] = palette[i]; }
        PALETTE_LATCH = 1;
        BmpDDev_give();
    }
    memcpy((void *)(at | UNCACHED), page, sizeof page);
}

/* The page as it is: for the film maker's web page, which has another screen. */
void d_look(const uint8_t **p, const uint32_t **colors_) { *p = page[0]; *colors_ = palette; }
