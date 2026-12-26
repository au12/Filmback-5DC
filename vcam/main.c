/*
 * main.c - the virtual 5D's command line.
 *
 *     vcam --card DIR [options] < script
 *
 * The script is one command a line, carried out in order:
 *
 *     wait MS                 let the camera run
 *     press BUTTON [COUNT]    trash, set, menu, play, info, jump, print,
 *                             wheel-up, wheel-down, up, down, left, right
 *     shoot FILE.CR2 [FILE.JPG]   take a photo
 *     half-press [MS]         the shutter button half down, for so long
 *     memory-kb N             the program gets no more than so much from Canon's pool
 *     screen FILE.PNG         save what the back screen shows
 *     until-file PATH MS      run until a file is on the card and closed
 *     until-log TEXT MS       run until the program's log says TEXT
 *     off [MS]                power switch off, then run until it is dark
 *                             (MS later; a second if not given)
 *     battery                 pull the battery now
 *     cut-at N                pull the battery at the Nth card operation
 *     fail-write N            the Nth write from now is refused
 *     fail-open N             the Nth open from now is refused
 *     free-kb N               the card has only this much room left
 *     card-out / card-in      open and close the card door
 *     new-folder              the camera goes on in the next DCIM folder
 *     adobe 0|1               files are called _MG_0001 instead of IMG_0001
 *     say TEXT                put a line in the output
 *     show NAME               a line with who has the screen, for tests
 *     stats                   processor and card use so far
 *     peek ADDRESS [COUNT]    words of memory, as the program sees them
 *     poke ADDRESS WORD       somebody writes to memory
 *     regs TASK               a task's registers
 *
 * The last line of output is RESULT, with what a test wants to know. The
 * exit status is 0 unless the program crashed.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "vcam.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct { uint32_t a; char n[64]; } sym;
static sym *g_sym; static int g_nsym;

static int by_addr(const void *a, const void *b)
{
    uint32_t x = ((const sym *)a)->a, y = ((const sym *)b)->a;
    return x < y ? -1 : x > y;
}

static void load_syms(const char *path)
{
    FILE *f = fopen(path, "r"); char line[256];
    if (!f) return;
    g_sym = calloc(20000, sizeof *g_sym);
    while (fgets(line, sizeof line, f) && g_nsym < 20000) {
        unsigned a; char t; char n[128];
        if (sscanf(line, "%x %c %127s", &a, &t, n) == 3 && strchr("tTwW", t) && n[0] != '$') {
            g_sym[g_nsym].a = a; snprintf(g_sym[g_nsym].n, sizeof g_sym->n, "%s", n); g_nsym++;
        }
    }
    fclose(f);
    qsort(g_sym, (size_t)g_nsym, sizeof *g_sym, by_addr);
}

typedef struct { const char *n; uint64_t c; } line_t;
static int by_cost(const void *a, const void *b)
{
    uint64_t x = ((const line_t *)a)->c, y = ((const line_t *)b)->c;
    return x > y ? -1 : x < y;
}

static void print_profile(vcam *v, const char *lines)
{
    line_t *l; int i; uint64_t tot = 0; uint32_t n = (v->c.prof_hi - v->c.prof_lo) >> 2, k;
    if (!v->c.prof || !g_nsym) return;
    l = calloc((size_t)g_nsym, sizeof *l);
    for (i = 0; i < g_nsym; i++) {
        uint32_t lo = g_sym[i].a, hi = i + 1 < g_nsym ? g_sym[i + 1].a : v->c.prof_hi;
        l[i].n = g_sym[i].n;
        for (k = lo; k < hi && k < v->c.prof_hi; k += 4)
            if (k >= v->c.prof_lo) l[i].c += v->c.prof[(k - v->c.prof_lo) >> 2];
        tot += l[i].c;
    }
    qsort(l, (size_t)g_nsym, sizeof *l, by_cost);
    printf("PROFILE (million cycles)\n");
    for (i = 0; i < g_nsym && i < 30 && l[i].c; i++)
        printf("  %10.2f  %5.1f%%  %s\n", (double)l[i].c / 1e6, 100.0 * (double)l[i].c / (double)tot, l[i].n);
    free(l);
    if (lines) {
        FILE *f = fopen(lines, "w");
        if (f) { for (k = 0; k < n; k++) if (v->c.prof[k]) fprintf(f, "%08x %llu\n", v->c.prof_lo + 4 * k, (unsigned long long)v->c.prof[k]); fclose(f); }
    }
}

static int file_there(vcam *v, const char *rel)
{
    char p[1024]; struct stat st; int i;
    snprintf(p, sizeof p, "%s/%s", v->card, rel);
    if (stat(p, &st) || !st.st_size) return 0;
    for (i = 0; i < VC_MAX_FILES; i++) if (v->f[i].used && !strcmp(v->f[i].path, p)) return 0;
    return 1;
}

static int log_says(vcam *v, const char *logfile, const char *text)
{
    char p[1024]; static char buf[1 << 20]; FILE *f; size_t n;
    snprintf(p, sizeof p, "%s/%s", v->card, logfile);
    f = fopen(p, "rb"); if (!f) return 0;
    n = fread(buf, 1, sizeof buf - 1, f); fclose(f);
    buf[n] = 0;
    return strstr(buf, text) != NULL;
}

static void run_ms(vcam *v, double ms)
{
    vc_run(v, v->c.cyc + (uint64_t)(ms * (double)VCAM_HZ / 1000.0));
}

/* What the busiest of the program's tasks has left of its stack, in bytes.
 * Canon's functions use the same stack, and here they don't. */
static int stack_left(vcam *v)
{
    int i, least = v->least_stack;
    for (i = 0; i < VC_MAX_TASKS; i++) {
        const vc_task *t = &v->t[i]; int n;
        if (t->state == T_FREE || !t->ours) continue;
        n = vc_stack_left(v, i);
        if (n < least) least = n;
        if (v->trace) printf("  stack of %s: %d of %u used\n", t->name, (int)(t->stack_hi - t->stack_lo) - n, t->stack_hi - t->stack_lo);
    }
    return least;
}

static void stats(vcam *v)
{
    int i;
    printf("STATS t=%.2fs insns=%.1fM dmiss=%.2fM imiss=%.2fM wb=%.2fM uncached=%.2fM\n",
           vc_seconds(v), (double)v->c.insns / 1e6, (double)v->c.dc_miss / 1e6,
           (double)v->c.ic_miss / 1e6, (double)v->c.dc_wb / 1e6, (double)v->c.unc_reads / 1e6);
    for (i = 0; i < VC_MAX_TASKS; i++)
        if (v->t[i].state != T_FREE && v->t[i].cpu)
            printf("  task %-16s prio %2d  cpu %8.2f s  state %d pc %08X sp %08X\n", v->t[i].name, v->t[i].prio,
                   (double)v->t[i].cpu / (double)VCAM_HZ, v->t[i].state, v->t[i].r[15], v->t[i].r[13]);
    printf("  card: %ld reads %.1f MB, %ld writes %.1f MB\n", v->card_reads,
           (double)v->bytes_read / 1e6, v->card_writes, (double)v->bytes_written / 1e6);
}

int main(int argc, char **argv)
{
    static vcam v; cpu_timing t = cpu_timing_default;
    const char *boot = NULL, *prof = NULL, *plines = NULL, *logfile = "FILMBACK/LOG.TXT";
    char line[1024], def[512]; int i, quiet = 0;
    const char *card = NULL, *btrace = NULL; int trace = 0, kind = 0, gentle_cache = 0, kbs = 0, us = 0, autooff = 0, review = 0, first = 0;
    int partial = 0, seed = 0, odd = 0, back = 0, menu = -1, hangs = 0, sticks = 0, late = -1, nosize = 0, layer = 0; uint32_t at = 0x00800000u;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i]; const char *n = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--card")) card = n, i++;
        else if (!strcmp(a, "--boot")) boot = n, i++;
        else if (!strcmp(a, "--profile")) prof = n, i++;
        else if (!strcmp(a, "--profile-lines")) plines = n, i++;
        else if (!strcmp(a, "--boot-trace")) btrace = n, i++;
        else if (!strcmp(a, "--log-file")) logfile = n, i++;
        else if (!strcmp(a, "--dcache")) t.dcache_kb = atoi(n), i++;
        else if (!strcmp(a, "--icache")) t.icache_kb = atoi(n), i++;
        else if (!strcmp(a, "--line-fill")) t.line_fill = atoi(n), i++;
        else if (!strcmp(a, "--card-kbs")) kbs = atoi(n), i++;
        else if (!strcmp(a, "--card-us")) us = atoi(n), i++;
        else if (!strcmp(a, "--auto-off")) autooff = atoi(n), i++;
        else if (!strcmp(a, "--review")) review = atoi(n), i++;
        else if (!strcmp(a, "--first-number")) first = atoi(n), i++;
        else if (!strcmp(a, "--seed")) seed = atoi(n), i++;
        else if (!strcmp(a, "--kind")) kind = 1;
        else if (!strcmp(a, "--coherent")) gentle_cache = 1;
        else if (!strcmp(a, "--cut-partial")) partial = 1;
        else if (!strcmp(a, "--start-at")) at = (uint32_t)strtoul(n, NULL, 16), i++;
        else if (!strcmp(a, "--odd")) odd = back = 1;
        else if (!strcmp(a, "--go-back")) back = atoi(n), i++;
        else if (!strcmp(a, "--menu-ms")) menu = atoi(n), i++;
        else if (!strcmp(a, "--photo-ms")) late = atoi(n), i++;
        else if (!strcmp(a, "--menu-hangs")) hangs = 1;
        else if (!strcmp(a, "--menu-sticks")) sticks = 1;
        else if (!strcmp(a, "--no-sizes")) nosize = 1;
        else if (!strcmp(a, "--photo-layer")) layer = atoi(n), i++;
        else if (!strcmp(a, "--trace")) trace = 1;
        else if (!strcmp(a, "--quiet")) quiet = 1;
        else { fprintf(stderr, "vcam: unknown option %s\n", a); return 2; }
    }
    if (!card) { fprintf(stderr, "vcam: --card DIR is needed\n"); return 2; }
    if (vc_init(&v, &t)) return 2;
    snprintf(v.card, sizeof v.card, "%s", card);
    v.log = quiet ? NULL : stdout; v.trace = trace; v.cut_partial = partial; v.odd = odd; v.go_back = back;
    v.start_at = at;
    if (kind) { v.short_reads = v.zero_reads = v.lazy_write = 0; }
    if (kind || gentle_cache) v.dma_invalidates = v.dma_cleans = 1;
    if (kbs) v.card_kbs = kbs;
    if (us) v.card_us = us;
    if (seed) v.rng = (uint32_t)seed * 7919u;
    v.auto_off_s = autooff; v.review_s = review;
    if (menu >= 0) v.menu_ms = menu;
    if (late >= 0) v.photo_ms = late;
    v.menu_hangs = hangs; v.menu_sticks = sticks; v.no_sizes = nosize; v.layer_how = layer;
    if (first) { v.file_number = first - 1; vc_prop_set(&v, 0x02010002u, (uint32_t)first - 1); }
    if (!boot) { snprintf(def, sizeof def, "%s/AUTOEXEC.BIN", card); boot = def; }
    if (vc_load_boot(&v, boot)) { fprintf(stderr, "vcam: cannot read %s\n", boot); return 2; }
    if (btrace) v.boot_trace = fopen(btrace, "w");
    if (prof) {
        load_syms(prof);
        v.c.prof_lo = 0x980000; v.c.prof_hi = 0xA00000;
        v.c.prof = calloc((v.c.prof_hi - v.c.prof_lo) >> 2, 8);
    }

    while (fgets(line, sizeof line, stdin)) {
        char cmd[32] = "", a1[600] = "", a2[600] = "";
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "%31s %599s %599s", cmd, a1, a2) < 1 || cmd[0] == '#') continue;
        if (v.crashed || v.dead || v.exits) {
            if (strcmp(cmd, "stats") && strcmp(cmd, "say") && strcmp(cmd, "screen") && strcmp(cmd, "peek") && strcmp(cmd, "regs")) continue;
        }
        if (!strcmp(cmd, "wait")) run_ms(&v, atof(a1));
        else if (!strcmp(cmd, "press")) {
            int b = vc_button(a1), n = a2[0] ? atoi(a2) : 1;
            if (b < 0) { fprintf(stderr, "vcam: no button called %s\n", a1); return 2; }
            while (n-- > 0 && !v.crashed && !v.dead) { vc_press(&v, b); run_ms(&v, 60); }
        }
        else if (!strcmp(cmd, "shoot")) { if (vc_shoot(&v, a1, a2)) { fprintf(stderr, "vcam: cannot shoot %s\n", a1); return 2; } }
        else if (!strcmp(cmd, "half-press")) vc_half_press(&v, a1[0] ? atoi(a1) : 100);
        else if (!strcmp(cmd, "screen")) vc_screenshot(&v, a1);
        else if (!strcmp(cmd, "until-file")) {
            double left = atof(a2);
            while (!file_there(&v, a1) && left > 0 && !v.crashed && !v.dead) { run_ms(&v, 20); left -= 20; }
            printf("%s %s at %.2f s\n", file_there(&v, a1) ? "FOUND" : "MISSING", a1, vc_seconds(&v));
        }
        else if (!strcmp(cmd, "until-log")) {
            char *q = strrchr(line, ' '); double left = q ? atof(q) : 0; char text[600]; int ok = 0;
            snprintf(text, sizeof text, "%s", line + 10); if ((q = strrchr(text, ' ')) != NULL) *q = 0;
            while (left > 0 && !v.crashed && !v.dead) { if ((ok = log_says(&v, logfile, text))) break; run_ms(&v, 100); left -= 100; }
            printf("%s \"%s\" at %.2f s\n", ok ? "LOGGED" : "NOT-LOGGED", text, vc_seconds(&v));
        }
        else if (!strcmp(cmd, "off")) { v.off_ms = atoi(a1); vc_power_switch_off(&v); run_ms(&v, v.off_ms ? v.off_ms + 10 : 1010); }
        else if (!strcmp(cmd, "battery")) vc_pull_battery(&v, "battery pulled");
        else if (!strcmp(cmd, "cut-at")) v.cut_at_op = (int)v.card_ops + atoi(a1);
        else if (!strcmp(cmd, "fail-write")) v.fail_write = atoi(a1);
        else if (!strcmp(cmd, "fail-open")) v.fail_open = atoi(a1);
        else if (!strcmp(cmd, "free-kb")) v.card_free_kb = atol(a1);
        else if (!strcmp(cmd, "memory-kb")) v.heap_most_kb = atoi(a1);
        else if (!strcmp(cmd, "card-out")) v.card_in = 0;
        else if (!strcmp(cmd, "card-in")) { v.card_in = 1; v.card_ready_at = v.c.cyc + VCAM_HZ / 5; }
        else if (!strcmp(cmd, "say")) printf("%s\n", line + 4);
        else if (!strcmp(cmd, "new-folder")) { v.folder_number++; v.file_number = 0; }
        else if (!strcmp(cmd, "adobe")) v.adobe = atoi(a1);
        else if (!strcmp(cmd, "show")) printf("SHOW %s display=%d menu=%d play=%d ours=%d buttons=%d heap=%d layer=%d\n", line + 5,
                                              v.display_on, v.in_menu, v.in_play, vc_painted_over(&v), v.buttons, vc_heap_kb(&v), vc_layer(&v));
        else if (!strcmp(cmd, "stats")) stats(&v);
        else if (!strcmp(cmd, "peek")) {
            uint32_t at = (uint32_t)strtoul(a1, NULL, 16); int n = a2[0] ? atoi(a2) : 8, k;
            for (k = 0; k < n; k++) printf("%s%08X", k & 7 ? " " : k ? "\n  " : "  ", cpu_peek32(&v.c, at + 4 * (uint32_t)k));
            printf("\n");
        }
        else if (!strcmp(cmd, "poke")) cpu_poke32(&v.c, (uint32_t)strtoul(a1, NULL, 16), (uint32_t)strtoul(a2, NULL, 16));
        else if (!strcmp(cmd, "regs")) {
            int k, t;
            for (t = 0; t < VC_MAX_TASKS; t++) if (v.t[t].state != T_FREE && !strcmp(v.t[t].name, a1)) {
                const uint32_t *r = v.cur == t ? v.c.r : v.t[t].r;
                for (k = 0; k < 16; k++) printf("%s r%d=%08X", k & 7 ? "" : k ? "\n " : " ", k, r[k]);
                printf("\n");
            }
        }
        else { fprintf(stderr, "vcam: unknown command %s\n", cmd); return 2; }
        fflush(stdout);
    }
    print_profile(&v, plines);
    printf("RESULT crashed=%d dead=%d canon=%d nvram=%ld flash=%ld ops=%ld unknown=%ld display=%d menu=%d play=%d ours=%d buttons=%d heap=%d layer=%d leds=%d stack=%d t=%.2f %s\n",
           v.crashed, v.dead, v.exits, v.nvram_writes, v.flash_writes, v.card_ops, v.unknown_calls,
           v.display_on, v.in_menu, v.in_play, vc_painted_over(&v), v.buttons, vc_heap_kb(&v), vc_layer(&v), v.leds, stack_left(&v), vc_seconds(&v), v.crashed ? v.why : "");
    i = v.crashed;
    if (v.boot_trace) fclose(v.boot_trace);
    vc_free(&v);
    return i;
}
