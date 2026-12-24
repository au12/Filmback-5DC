/*
 * lab.c - Filmback's engine and its film shelf, for the film maker's web page.
 *
 * Nothing about a film is worked out a second time for the page. This file
 * calls the functions the camera calls: the same recipe reader, the same film,
 * the same grain, the same glow. A raw from a 5D is developed by the very same
 * fb_develop(), dot for dot. And the camera's screen on the page is drawn by
 * the camera's own shelf.c, can.c and draw.c.
 *
 * The page sees plain functions that take addresses. All memory comes from
 * lab_room(), which is one big piece that starts over with lab_clear().
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "../app/app.h"
#include "../engine/fb_int.h"

#define PAGE __attribute__((visibility("default")))

/* ------------------------------------------------------------- memory */

extern uint8_t __heap_base;
static uintptr_t used, kept_up_to;

PAGE void *lab_room(uint32_t n)
{
    uintptr_t at, end = (uintptr_t)__builtin_wasm_memory_size(0) << 16;
    if (!used) used = (uintptr_t)&__heap_base;
    at = (used + 63) & ~(uintptr_t)63;
    if (at + n > end && __builtin_wasm_memory_grow(0, ((at + n - end) >> 16) + 1) == (size_t)-1) return NULL;
    used = at + n;
    return (void *)at;
}
PAGE void lab_keep(void) { kept_up_to = used; }       /* what is there now stays */
PAGE void lab_clear(void) { if (kept_up_to) used = kept_up_to; }

/* ------------------------------------------------------------- the film */

static fb_film the_film;
static fb_tables tables __attribute__((aligned(32)));
#define N 33
static float cube_in[N * N * N * 3], cube[N * N * N * 3];
static float step_of[256];              /* how much a step of grain shows at each brightness */

/* 0, or the number of the line with the mistake; -1: it has no name. */
PAGE int lab_film(const char *text, uint32_t n)
{
    int line = 0, r, g, b, i; float *c = cube_in;
    if (fb_film_parse(text, n, &the_film, &line)) return line ? line : -1;
    if (fb_film_bake(&the_film, fb_matrix_5d, &tables)) return -1;
    if (cube_in[3] == 0) for (b = 0; b < N; b++) for (g = 0; g < N; g++) for (r = 0; r < N; r++, c += 3) {
        c[0] = (float)r * 255.0f / (N - 1); c[1] = (float)g * 255.0f / (N - 1); c[2] = (float)b * 255.0f / (N - 1);
    }
    fb_film_look(&the_film, cube_in, N * N * N, cube);
    for (i = 0; i < 256; i++) step_of[i] = 0;
    for (i = 8; i < FB_TONE_N - 8; i++) {
        int y = (tables.tone[i] >> 3) + 128; float s = (float)(tables.tone[i + 8] - tables.tone[i - 8]) / 128.0f;
        if (y >= 0 && y < 256 && s > step_of[y]) step_of[y] = s;
    }
    return 0;
}

/* From a plain print to this film. in, out: red, green, blue, anything. */
PAGE void lab_colors(const uint8_t *in, uint8_t *out, uint32_t n)
{
    static const float k = (N - 1) / 255.0f;
    for (; n--; in += 4, out += 4) {
        float r = in[0] * k, g = in[1] * k, b = in[2] * k; int i = (int)r, j = (int)g, l = (int)b, c; const float *p;
        if (i > N - 2) i = N - 2;
        if (j > N - 2) j = N - 2;
        if (l > N - 2) l = N - 2;
        r -= (float)i; g -= (float)j; b -= (float)l;
        p = cube + ((l * N + j) * N + i) * 3;
        for (c = 0; c < 3; c++, p++) {
            float a0 = p[0] + (p[3] - p[0]) * r, a1 = p[N * 3] + (p[N * 3 + 3] - p[N * 3]) * r;
            const float *q = p + N * N * 3;
            float b0 = q[0] + (q[3] - q[0]) * r, b1 = q[N * 3] + (q[N * 3 + 3] - q[N * 3]) * r;
            a0 += (a1 - a0) * g; b0 += (b1 - b0) * g;
            out[c] = (uint8_t)(a0 + (b0 - a0) * b + 0.5f);
        }
        out[3] = 255;
    }
}

static int clamp8(float v) { return v < 0 ? 0 : v > 255.0f ? 255 : (int)(v + 0.5f); }

/* The glow round bright lights, over a finished picture; the sums are those of
 * glow_make() and glow_tile(). */
#define GW 192
#define GH 128
static uint16_t glow[GW * GH], near[GW * GH];

static void soften(uint16_t *g, uint32_t k0, uint32_t k1)
{
    int x, y;
    for (y = 0; y < GH; y++) {
        uint16_t *p = g + y * GW; uint32_t a = p[0], b = p[0], c;
        for (x = 0; x < GW; x++) { c = x + 1 < GW ? p[x + 1] : b; p[x] = (uint16_t)((k0 * b + k1 * (a + c) + 128) >> 8); a = b; b = c; }
    }
    for (x = 0; x < GW; x++) {
        uint16_t *p = g + x; uint32_t a = p[0], b = p[0], c;
        for (y = 0; y < GH; y++) { c = y + 1 < GH ? p[(y + 1) * GW] : b; p[y * GW] = (uint16_t)((k0 * b + k1 * (a + c) + 128) >> 8); a = b; b = c; }
    }
}

PAGE void lab_glow(uint8_t *px, int w, int h)
{
    int x, y, i, n, any = 0; uint32_t var, k1, k0, white; float tint[3];
    static uint32_t sum[GW]; static uint16_t cnt[GW], lamp[GW];
    if (!tables.has_glow || w < GW || h < GH) return;
    {   /* what this film makes of white */
        const float *q = cube + (N * N * N - 1) * 3;
        white = (uint32_t)FB_CLAMP((int)(0.3f * q[0] + 0.59f * q[1] + 0.11f * q[2]), 128, 255);
    }
    for (y = i = 0; i < GH; i++) {
        memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt); memset(lamp, 0, sizeof lamp);
        for (; y < (i + 1) * h / GH; y++) for (x = 0; x < w; x++) {
            const uint8_t *p = px + (y * w + x) * 4; int c = x * GW / w;
            uint32_t l = FB_MIN(((77u * p[0] + 150u * p[1] + 29u * p[2]) >> 8) * 255u / white, 255u);
            sum[c] += l * l; cnt[c]++;              /* added up as light, as the camera does */
            if (l > 244) lamp[c]++;
        }
        for (x = 0; x < GW; x++) {
            int l = (int)FB_MIN((uint32_t)__builtin_sqrtf((float)sum[x] / (float)FB_MAX(cnt[x], 1)), 255u);
            any |= glow[i * GW + x] = (uint16_t)((tables.glow_map[FB_MIN(l + lamp[x] * 160 / FB_MAX(cnt[x], 1), 255)] * (64 + FB_MIN(lamp[x] * 2400 / FB_MAX(cnt[x], 1), 960))) >> 4);
        }
    }
    if (!any) return;
    var = (uint32_t)(tables.hal_radius * tables.hal_radius) * 256 * 59 / 30000;
    n = (int)(var / 128) + 1; if (n > 12) n = 12;
    k1 = var / (uint32_t)(2 * n); if (k1 > 85) k1 = 85;
    k0 = 256 - 2 * k1;
    for (i = 0; i < n; i++) soften(glow, k0, k1);
    memcpy(near, glow, sizeof near);
    for (i = 0; i < n + 4; i++) soften(glow, 86, 85);
    for (i = 0; i < GW * GH; i++) {
        uint32_t v = (near[i] * 13u + glow[i] * 5u) >> 4;
        glow[i] = (uint16_t)(v ? v * 640 / (v + 640) : 0);
    }
    {   /* its color again, out of brightness and two differences */
        float yy = (float)tables.hal_y / 4096.0f, cb = (float)tables.hal_cb / 4096.0f, cr = (float)tables.hal_cr / 4096.0f;
        tint[0] = yy + 1.402f * cr; tint[1] = yy - 0.344f * cb - 0.714f * cr; tint[2] = yy + 1.772f * cb;
    }
    for (y = 0; y < h; y++) {
        float fy = ((float)y + 0.5f) * GH / (float)h - 0.5f; int y0, y1;
        if (fy < 0) fy = 0;
        y0 = (int)fy; if (y0 > GH - 1) y0 = GH - 1;
        y1 = FB_MIN(y0 + 1, GH - 1); fy -= (float)y0;
        for (x = 0; x < w; x++) {
            uint8_t *p = px + (y * w + x) * 4; int x0, x1, c; float fx = ((float)x + 0.5f) * GW / (float)w - 0.5f, g, room;
            if (fx < 0) fx = 0;
            x0 = (int)fx; if (x0 > GW - 1) x0 = GW - 1;
            x1 = FB_MIN(x0 + 1, GW - 1); fx -= (float)x0;
            g = ((float)glow[y0 * GW + x0] * (1 - fx) + (float)glow[y0 * GW + x1] * fx) * (1 - fy) + ((float)glow[y1 * GW + x0] * (1 - fx) + (float)glow[y1 * GW + x1] * fx) * fy;
            if (g < 1) continue;
            g *= 2.0f / 2048.0f;
            room = 255.0f - (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]);
            for (c = 0; c < 3; c++) p[c] = (uint8_t)clamp8((float)p[c] + g * tint[c] * room);
        }
    }
}

/* Grain. big: how many dots of a full-size print go into one of these, 1 for a
 * look through the loupe; many dots even each other out, as they do for the eye. */
PAGE void lab_grain(uint8_t *px, int w, int h, float big, uint32_t seed)
{
    enum { D = FB_GRAIN_DIM };
    static float tile[D * D]; const int16_t *g = (const int16_t *)tables.grain;
    int x, y, i, j, b = big < 1.5f ? 1 : big > 8 ? 8 : (int)(big + 0.5f);
    if (!tables.has_grain) return;
    for (y = 0; y < D; y++) for (x = 0; x < D; x++) {
        int s = 0;
        for (j = 0; j < b; j++) for (i = 0; i < b; i++) s += g[((y * b + j) & (D - 1)) * D + ((x * b + i + (y * b / D) * 37 + (x * b / D) * 0) & (D - 1))];
        tile[y * D + x] = (float)s / (float)(b * b);
    }
    for (y = 0; y < h; y++) {
        uint32_t r = seed * 2246822519u + (uint32_t)(y >> 4) * 2654435761u; int shift, down;
        r ^= r >> 15; r *= 0x85EBCA6Bu; r ^= r >> 13;
        shift = (int)(r & (D - 1)); down = (int)(r >> 8 & (D - 1));
        for (x = 0; x < w; x++) {
            uint8_t *p = px + (y * w + x) * 4; int l = (77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8;
            float d = tile[((y + down) & (D - 1)) * D + ((x + shift) & (D - 1))] * step_of[l];
            p[0] = (uint8_t)clamp8((float)p[0] + d); p[1] = (uint8_t)clamp8((float)p[1] + d); p[2] = (uint8_t)clamp8((float)p[2] + d);
        }
    }
}

/* ------------------------------------------- a raw, as the camera does it */

static const uint8_t *raw_at; static uint32_t raw_size;
static uint8_t *print_at; static uint32_t print_room;

static void io_start(void *ctx, fb_job *j)
{
    (void)ctx;
    j->got = -1;
    if (j->write) {
        if (j->off + j->len <= print_room) { memcpy(print_at + j->off, j->buf, j->len); j->got = (int32_t)j->len; }
    } else if (j->off < raw_size) {
        uint32_t n = FB_MIN(j->len, raw_size - j->off);
        memcpy(j->buf, raw_at + j->off, n); j->got = (int32_t)n;
    } else j->got = 0;
}
static void io_finish(void *ctx, fb_job *j) { (void)ctx; (void)j; }
static int io_tick(void *ctx, int done, int total) { (void)ctx; (void)done; (void)total; return 0; }
static fb_result last;

/* The size of the print, or minus what went wrong. */
PAGE int lab_develop(const uint8_t *raw, uint32_t n, uint8_t *print, uint32_t room, int quality, uint32_t seed)
{
    fb_work w; fb_opts o; int i, rc; static const fb_io io = { NULL, io_start, io_finish, io_tick, NULL };
    raw_at = raw; raw_size = n; print_at = print; print_room = room;
    memset(&w, 0, sizeof w); memset(&o, 0, sizeof o);
    for (i = 0; i < FB_M_PARTS; i++) if (!(w.part[i] = lab_room(fb_need(i) + 64))) return -FB_E_MEMORY;
    o.quality = (uint8_t)quality; o.seed = seed; o.software = "Filmback " VERSION; o.note = the_film.name;
    rc = fb_develop(&w, &io, &tables, &o, &last);
    return rc ? -rc : (int)last.bytes;
}
PAGE const char *lab_error(int code) { return fb_error(code); }
PAGE int lab_turned(void) { return last.raw.orientation; }

/* ------------------------------------------ the shelf, as the camera draws it */

volatile int going_off, new_photos; volatile uint32_t last_photo;
state st; static int again;
static struct { const char *text; int n; char name[FILE_NAME]; } files[FILMS]; static int nfiles;
extern int put_list(char *out, int room, const char *f, va_list ap);

void note(const char *f, ...) { (void)f; }
void BmpDDev_take(void) { }
void BmpDDev_give(void) { }
void ui_soon(void) { again = 1; }
void ui_back(void) { }
void ui_go(const screen *s) { (void)s; }
int  roll_get(int n, roll *r) { (void)n; (void)r; return 0; }
void roll_put(const roll *r) { (void)r; }
int  state_save(void) { return 1; }
const screen load_film;

int card_read(const char *path, void *to, uint32_t room)
{
    int i, k = len(path); const char *n = path;
    for (i = 0; i < k; i++) if (path[i] == '/') n = path + i + 1;
    for (i = 0; i < nfiles; i++) if (same(files[i].name, n)) {
        uint32_t m = FB_MIN((uint32_t)files[i].n, room);
        memcpy(to, files[i].text, m); return (int)m;
    }
    return -1;
}
int card_list(const char *folder, card_each fn, void *ctx)
{
    int i; static struct fio_file f;
    (void)folder;
    for (i = 0; i < nfiles; i++) { memset(&f, 0, sizeof f); copy(f.name, files[i].name, FILE_NAME); if (!fn(ctx, &f)) break; }
    return nfiles;
}

PAGE void shelf_empty(void) { nfiles = 0; }
PAGE void shelf_put(const char *name, const char *text, int n) { if (nfiles < FILMS) { copy(files[nfiles].name, name, FILE_NAME); files[nfiles].text = text; files[nfiles++].n = n; } }
PAGE int  shelf_open(const char *front) { films_load(); copy(st.set.film, front, FILE_NAME); shelf.enter(); return films; }
PAGE void shelf_key(int k) { shelf.key(k); }
/* Draws it once. Returns whether something still moves. */
PAGE int  shelf_draw(uint8_t *px)
{
    int x, y; const uint8_t *page; const uint32_t *colors;
    again = 0;
    shelf.draw();
    d_look(&page, &colors);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++, px += 4) {
        uint32_t c = colors[x & 1 ? page[y * (W / 2) + (x >> 1)] >> 4 : page[y * (W / 2) + (x >> 1)] & 15];
        float l = (float)((int)(c >> 16 & 255) - 16) * 255.0f / 219.0f, u = (float)(int8_t)(c >> 8) * 255.0f / 224.0f, v = (float)(int8_t)c * 255.0f / 224.0f;
        px[0] = (uint8_t)clamp8(l + 1.402f * v); px[1] = (uint8_t)clamp8(l - 0.344f * u - 0.714f * v); px[2] = (uint8_t)clamp8(l + 1.772f * u); px[3] = 255;
    }
    return again;
}
