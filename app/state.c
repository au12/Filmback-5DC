/*
 * state.c - the settings and the rolls, and keeping them on the card.
 *
 * They are written to two files in turn. Whatever happens in the middle of
 * writing one, the other still holds the state before that.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

#define STATE_MAGIC   0x54534246u       /* "FBST" */
#define STATE_VERSION 1

state st;

typedef struct { uint32_t magic, version, count, size, check; state s; } saved;
static saved box;
static uint32_t count;                  /* goes up with every save        */
static struct semaphore *busy;

static const char *name(int k) { return k ? DIR "/STATE2.DAT" : DIR "/STATE1.DAT"; }

static int good(const saved *b, int n)
{
    return n >= (int)(sizeof *b - sizeof b->s) && b->magic == STATE_MAGIC && b->version == STATE_VERSION &&
           b->size <= sizeof b->s && n == (int)(sizeof *b - sizeof b->s + b->size) && crc32(&b->s, b->size) == b->check;
}

/* Until 0.2 the films had names of their own. Rolls that were loaded or
 * developed then go on with the film that each of them stood for. */
static void rename_film(char *file)
{
    static const char *const was[][2] = {
        { "LINEN400.FLM", "PORTR400.FLM" }, { "HONEY200.FLM", "GOLD200.FLM" }, { "MINT400.FLM", "PRO400H.FLM" },
        { "CORNER.FLM", "SUPERIA4.FLM" }, { "CARMINE.FLM", "EKTAR100.FLM" }, { "STUDIO.FLM", "PROVIA.FLM" },
        { "ALPINE50.FLM", "VELVIA50.FLM" }, { "POSTCARD.FLM", "KODACHRM.FLM" }, { "MATINEE.FLM", "CINE800T.FLM" },
        { "NEWSPRNT.FLM", "TRIX400.FLM" }, { "SILVER.FLM", "ACROS100.FLM" }, { "MIDNIGHT.FLM", "DELTA32.FLM" } };
    char path[48]; int i;
    for (i = 0; i < COUNT(was) && !same(file, was[i][0]); i++) { }
    if (i == COUNT(was)) return;
    put(path, sizeof path, DIR "/FILMS/%s", file);
    if (card_size(path) > 0) return;                        /* it is still there */
    put(path, sizeof path, DIR "/FILMS/%s", was[i][1]);
    if (card_size(path) > 0) copy(file, was[i][1], FILE_NAME);
}

/* Values that a later version, or bad luck, could have left behind. */
static void sane(void)
{
    int i, k;
    if (st.set.quality > 1) st.set.quality = 0;
    if (st.set.wb > 1) st.set.wb = 0;
    if (st.set.picture > PICTURE_OFF) st.set.picture = PICTURE_OPENING;
    if (st.set.full > FULL_SCREEN) st.set.full = FULL_DEVELOPS;
    if (st.set.sheet > 1) st.set.sheet = 0;
    if (st.set.stamp > 3) st.set.stamp = 0;
    if (st.set.layer > 1) st.set.layer = 0;
    if (st.set.push < -9 || st.set.push > 9) st.set.push = 0;
    st.set.film[FILE_NAME - 1] = 0;
    rename_film(st.set.film);
    for (i = k = 0; i < ROLLS; i++) {
        roll *r = &st.r[i];
        r->film[FILE_NAME - 1] = 0;
        rename_film(r->film);
        if (!r->number || r->number > 9999 || r->is < ROLL_LOADED || r->is > ROLL_DONE) continue;
        if (r->push < -9 || r->push > 9) r->push = 0;
        if (k != i) st.r[k] = *r;
        k++;
    }
    for (; k < ROLLS; k++) memset(&st.r[k], 0, sizeof st.r[k]);
    if (!st.next_number || st.next_number > 9999) st.next_number = 1;
}

void state_load(void)
{
    int k, found = 0;
    busy = create_named_semaphore("FbState", 1);
    memset(&st, 0, sizeof st);
    st.set.length = 36;
    for (k = 0; k < 2; k++) {
        int n = card_read(name(k), &box, sizeof box);
        if (!good(&box, n)) { if (n >= 0) note("%s is damaged; using the other one", name(k)); continue; }
        if (found && (int32_t)(box.count - count) < 0) continue;
        memset(&st, 0, sizeof st);
        memcpy(&st, &box.s, box.size);
        count = box.count; found = 1;
    }
    sane();
    if (st.set.layer_went == LAYER_TRYING) { st.set.layer = 0; st.set.layer_went = LAYER_FAILED; note("the photo layer did not come back: off again"); }
}

int state_save(void)
{
    int ok;
    take_semaphore(busy, 0);
    count++;
    box.magic = STATE_MAGIC; box.version = STATE_VERSION; box.count = count; box.size = sizeof st;
    memcpy(&box.s, &st, sizeof st);
    box.check = crc32(&box.s, sizeof st);
    ok = card_write(name((int)(count & 1)), &box, sizeof box);
    give_semaphore(busy);
    if (!ok) note("the state could not be saved");
    return ok;
}

/* ------------------------------------------------------------- the rolls
 * The lab and the screens both use the list, and it moves: a roll is known
 * by its number, and handed out as a copy. */

int roll_get(int number, roll *out)
{
    int i, found = 0;
    take_semaphore(busy, 0);
    for (i = 0; i < ROLLS && !found; i++)
        if (st.r[i].number && (number ? st.r[i].number == number : st.r[i].is == ROLL_LOADED)) { *out = st.r[i]; found = 1; }
    give_semaphore(busy);
    return found;
}

void roll_put(const roll *r)
{
    int i;
    take_semaphore(busy, 0);
    for (i = 0; i < ROLLS; i++) if (st.r[i].number == r->number) { st.r[i] = *r; break; }
    give_semaphore(busy);
}

/* How many older rolls have this photo as well: it is printed on another film then. */
int roll_older(const roll *r, uint32_t key)
{
    int i, n = 0, mine = 0;
    take_semaphore(busy, 0);
    for (i = 0; i < ROLLS; i++) {       /* newest first */
        if (!st.r[i].number) continue;
        if (st.r[i].number == r->number) mine = 1;
        else if (mine && key > st.r[i].from && (st.r[i].is == ROLL_LOADED || key <= st.r[i].to)) n++;
    }
    give_semaphore(busy);
    return n;
}

/* Is there a place for another one? Only finished rolls may be forgotten. */
static int place(void)
{
    int i;
    for (i = 0; i < ROLLS; i++) if (!st.r[i].number) return i;
    for (i = ROLLS - 1; i >= 0; i--) if (st.r[i].is == ROLL_DONE) return i;
    return -1;
}

int roll_add(roll *r)
{
    int i, k;
    take_semaphore(busy, 0);
    k = place();
    if (k >= 0) {
        r->number = st.next_number++;
        if (st.next_number > 9999) st.next_number = 1;
        for (i = k; i > 0; i--) st.r[i] = st.r[i - 1];
        st.r[0] = *r;
    }
    give_semaphore(busy);
    return k >= 0;
}

int rolls_that_are(int is)
{
    int i, n = 0;
    for (i = 0; i < ROLLS; i++) n += st.r[i].number && st.r[i].is == is;
    return n;
}
