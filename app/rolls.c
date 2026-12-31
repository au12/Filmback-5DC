/*
 * rolls.c - which photos are on which roll.
 *
 * Nothing of Filmback's runs while you shoot. A roll only remembers after
 * which photo it was loaded; its frames are the raws that come after that
 * one on the card, up to the roll's length. Whatever comes after a full
 * roll is on the next one, which has the same film. All of that is worked
 * out here, from the card, when somebody wants to know.
 *
 * A photo is a number: its folder, its number in there, and whether it is
 * called IMG_ or _MG_ (which the camera does for Adobe RGB). In that order,
 * they are in the order they were taken in.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

uint32_t photo[PHOTOS];
int photos, jpeg_only;
volatile int looks;

#define KEY(folder, number, adobe) ((uint32_t)(folder) * 20000u + (uint32_t)(number) * 2u + (uint32_t)(adobe))
#define FOLDER(key) ((int)((key) / 20000u))
#define NUMBER(key) ((int)((key) % 20000u / 2u))

#define FOLDERS 40
static struct { int number; char name[9]; } folder[FOLDERS];
static int folders;

static uint32_t jpeg[600];              /* JPEGs since the roll was loaded */
static int jpegs;
static uint32_t since;

static int digits(const char *s, int n)
{
    int v = 0;
    while (n--) { if (*s < '0' || *s > '9') return -1; v = v * 10 + *s++ - '0'; }
    return v;
}

static int each_folder(void *ctx, const struct fio_file *f)
{
    int n;
    (void)ctx;
    if (!(f->mode & 0x10) || len(f->name) != 8 || (n = digits(f->name, 3)) < 100 || folders == FOLDERS) return 1;
    folder[folders].number = n;
    copy(folder[folders].name, f->name, 9);
    folders++;
    return 1;
}

static int each_file(void *ctx, const struct fio_file *f)
{
    const char *s = f->name; int n, adobe, where = *(int *)ctx; uint32_t key;
    if ((f->mode & 0x10) || len(s) != 12 || (n = digits(s + 4, 4)) < 0) return 1;
    adobe = !memcmp(s, "_MG_", 4);
    if (!adobe && memcmp(s, "IMG_", 4)) return 1;
    key = KEY(where, n, adobe);
    if (!memcmp(s + 8, ".CR2", 4)) { if (photos < PHOTOS) photo[photos++] = key; }
    else if (!memcmp(s + 8, ".JPG", 4) && key > since && jpegs < COUNT(jpeg)) jpeg[jpegs++] = key;
    return 1;
}

static void in_order(uint32_t *a, int n)
{
    int gap, i, k;
    for (gap = 1; gap < n / 3; gap = gap * 3 + 1) { }
    for (; gap > 0; gap /= 3)
        for (i = gap; i < n; i++) {
            uint32_t x = a[i];
            for (k = i; k >= gap && a[k - gap] > x; k -= gap) a[k] = a[k - gap];
            a[k] = x;
        }
}

int photo_after(uint32_t key)
{
    int a = 0, b = photos;
    while (a < b) { int m = (a + b) / 2; if (photo[m] > key) b = m; else a = m + 1; }
    return a;
}

/* Full rolls make way for the next. */
static int settle(void)
{
    int changed = 0; roll r;
    while (roll_get(0, &r)) {
        int at = photo_after(r.from), n = photos - at; roll next;
        if (!r.length || n <= r.length || rolls_that_are(ROLL_WAITING) >= ROLLS - 2) {
            if (r.frames != n) { r.frames = (uint16_t)n; roll_put(&r); changed = 1; }
            break;
        }
        r.frames = r.length; r.to = photo[at + r.length - 1]; r.is = ROLL_WAITING;
        roll_put(&r);
        next = r;
        next.is = ROLL_LOADED; next.from = r.to; next.to = next.done = 0;
        next.frames = next.prints = next.failed = 0; next.seconds = 0;
        changed = 1;
        if (!roll_add(&next)) break;
        note("roll %d is full; roll %d goes on after %d-%04d", r.number, next.number, FOLDER(r.to), NUMBER(r.to));
    }
    return changed;
}

void rolls_look(void)
{
    int i, before, taken = new_photos; roll r; uint32_t t = now();
    new_photos = 0;
    since = roll_get(0, &r) ? r.from : ~0u;
    folders = jpegs = photos = 0;
    card_list("A:/DCIM/", each_folder, NULL);
    for (i = 0; i < folders; i++) {
        char path[24];
        put(path, sizeof path, "A:/DCIM/%s/", folder[i].name);
        before = photos;
        card_list(path, each_file, &folder[i].number);
        if (photos != before && going_off) break;
    }
    if (going_off) return;              /* half a look is worse than none */
    in_order(photo, photos);
    /* JPEGs after the last raw: the camera isn't saving raws any more */
    for (i = jpeg_only = 0; i < jpegs; i++) jpeg_only += !photos || jpeg[i] > photo[photos - 1];
    if (settle()) state_save();
    looks++;
    if (looks == 1 || st.set.detail) note("%d raws in %d folders, %d ms; %d taken since the last look", photos, folders, (int)(now() - t), taken);
}

static const char *folder_name(int n)
{
    static char made_up[9]; int i;
    for (i = 0; i < folders; i++) if (folder[i].number == n) return folder[i].name;
    put(made_up, sizeof made_up, "%dEOS5D", n);
    return made_up;
}

void photo_name(uint32_t key, char *out) { put(out, 9, "%s%04d", key & 1 ? "_MG_" : "IMG_", NUMBER(key)); }

void photo_path(uint32_t key, char *out)
{
    char n[9];
    photo_name(key, n);
    put(out, 40, "A:/DCIM/%s/%s.CR2", folder_name(FOLDER(key)), n);
}

/* A roll's own folder. Its name is not one the camera takes for its own, so
 * the numbering of your photos stays as it is; and it is in DCIM, where
 * programs that import photos look.
 *
 * In there a print has a name of its own, so that it can lie in one folder with
 * the camera's JPEG: IMG_0042 becomes FB_0042, on a second film FB2_0042, and so
 * on; _MG_0042 becomes _FB_0042 and _F2_0042. The camera takes no more than eight
 * letters. Beside its raw it keeps the raw's name, or Canon's playback would not
 * know that they belong together. */
void print_path(const roll *r, uint32_t key, int beside, char *out)
{
    static const char nth[] = "23456789ACDEGHJKLMNPQRSTUVWXYZ";       /* no B: _FB_ is the first */
    int at = photo_after(r->from), older = beside ? 0 : MIN(roll_older(r, key), (int)sizeof nth - 1); char n[9];
    photo_name(key, n);
    if (beside) { put(out, 40, "A:/DCIM/%s/%s.JPG", folder_name(FOLDER(key)), n); return; }
    /* a roll that runs on into another folder could have a number twice */
    if (at < photos && FOLDER(photo[at]) != FOLDER(key)) put(n, sizeof n, "%d%c%04d", FOLDER(key), 'F' + MIN(older, 20), NUMBER(key));
    else if (older) put(n, sizeof n, key & 1 ? "_F%c_%04d" : "FB%c_%04d", nth[older - 1], NUMBER(key));
    else put(n, sizeof n, key & 1 ? "_FB_%04d" : "FB_%04d", NUMBER(key));
    put(out, 40, "A:/DCIM/ROLL%04d/%s.JPG", r->number, n);
}

void proof_path(const roll *r, uint32_t key, char *out)
{
    char n[9];
    photo_name(key, n);
    put(out, 48, DIR "/PROOFS/ROLL%04d/%s.PRF", r->number, n);
}

int photos_loose(uint32_t *from)
{
    int i; uint32_t last = 0;
    for (i = 0; i < ROLLS; i++) {
        if (!st.r[i].number) continue;
        if (st.r[i].is == ROLL_LOADED) { *from = 0; return 0; }
        last = MAX(last, st.r[i].to);
    }
    *from = last;
    return photos - photo_after(last);
}
