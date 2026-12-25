/*
 * tile.S - rendering a tile, for ARM946E-S.
 *
 * The same results as fb_tile_green_c and fb_tile_render_c in tile.c, which
 * explain what is being worked out. Here the order of things is what
 * matters: nothing waits for a load, and nothing is kept in a register that
 * is as quick to load again.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm
        .section .text.fb_render, "ax", %progbits

        /* fb_tile, in fb_int.h */
        .equ    T_NODE,   0
        .equ    T_TONE,   4
        .equ    T_AXIS_D, 8
        .equ    T_THR,    16
        .equ    T_CLIP,   20
        .equ    T_GLINE,  24
        .equ    T_CLINE,  28
        .equ    T_Y,      32
        .equ    T_C,      36
        .equ    T_GREEN,  40
        .equ    T_CHROMA, 400
        .equ    T_LEFT,   640

        .equ    ROW,      4640 * 2      /* FB_STRIDE, in bytes */

/* ------------------------------------------------------------------------
 * void fb_tile_green_arm(fb_tile *t, const uint16_t *raw, int half)
 *
 * raw is on a 32-byte boundary, and so is every row: the loop below ends
 * when its pointer is.
 */
p       .req r0                         @ this group of four in the raw
gp      .req r1                         @ and in green
cp      .req r2                         @ and in chroma
row     .req r3
rg      .req r4                         @ red (low half) and green
hh      .req r5                         @ four times green, going across
dh      .req r6                         @ how much changes across
bb      .req r7                         @ the row above
gb      .req r8                         @ green (low half) and blue
ee      .req r9                         @ the row two below
dv      .req r10
vv      .req r11
t       .req r12
u       .req lr

/* u = green, >> 19 to come, from hh, vv, dh, dv */
.macro  PICK
        ldr     t, [sp]                 @ the threshold
        sub     dh, dh, dv
        add     u, hh, vv
        cmp     dh, t
        movgt   u, vv, lsl #1
        cmn     dh, t
        movlt   u, hh, lsl #1
        mov     u, u, asr #19
.endm

        .global fb_tile_green_arm
        .type   fb_tile_green_arm, %function
        .balign 32
fb_tile_green_arm:
        stmfd   sp!, {r4-r11, lr}
        add     r3, r0, #T_LEFT
        cmp     r2, #0
        addne   r3, r3, #88
        stmfd   sp!, {r0, r3}           @ [sp]: t, then the columns
        mov     r12, r0
        mov     p, r1
        add     gp, r12, #T_GREEN
        add     cp, r12, #T_CHROMA

        /* what the tile on the left worked out for this one */
        ldmia   r3!, {r4-r11, lr}
        str     r4, [gp], #36
        str     r5, [gp], #36
        str     r6, [gp], #36
        str     r7, [gp], #36
        str     r8, [gp], #36
        str     r9, [gp], #36
        str     r10, [gp], #36
        str     r11, [gp], #36
        str     lr, [gp], #36
        ldmia   r3!, {r4-r11, lr}
        str     r4, [gp], #-320         @ on to the second word of the first row
        stmia   cp, {r5, r6}
        add     cp, cp, #40
        stmia   cp, {r7, r8}
        add     cp, cp, #40
        stmia   cp, {r9, r10}
        add     cp, cp, #40
        stmia   cp, {r11, lr}
        add     cp, cp, #40
        ldmia   r3, {r4-r7}
        stmia   cp, {r4, r5}
        add     cp, cp, #40
        stmia   cp, {r6, r7}
        sub     cp, cp, #200 - 4
        /* and the tile above */
        ldr     lr, [r12, #T_GLINE]
        ldmia   lr!, {r4-r11}
        stmia   gp, {r4-r11}
        add     gp, gp, #36
        ldmia   lr, {r4-r11}
        stmia   gp, {r4-r11}
        ldr     lr, [r12, #T_CLINE]
        ldmia   lr!, {r4-r11}
        stmia   cp, {r4-r11}
        add     cp, cp, #40
        ldmia   lr, {r4-r11}
        stmia   cp, {r4-r11}

        add     gp, gp, #36             @ green[2 * 9 + 1]
        sub     cp, cp, #4 - 2          @ the high half before chroma[10 + 1]
        ldr     r4, [r12, #T_THR]
        mov     r5, #4
        stmfd   sp!, {r4, r5}           @ [sp]: threshold, [sp, #4]: rows to go
        mov     row, #ROW & 0xFF00
        orr     row, row, #ROW & 0x00FF
        add     p, p, row, lsl #1

        /* ---- red: green across */
2:      ldr     rg, [p, #4]!
        ldr     u, [p, #-4]
        ldr     ee, [p, #4]
        mov     vv, rg, lsl #17         @ twice the red
        sub     dh, vv, u, lsl #16
        subs    dh, dh, ee, lsl #16
        add     t, u, rg
        add     hh, dh, t, lsl #1
        rsbmi   dh, dh, #0
        subs    t, u, rg
        ldr     u, [p, -row, lsl #1]
        rsbmi   t, t, #0
        ldr     ee, [p, row, lsl #1]
        add     dh, dh, t
        /* and down */
        ldr     bb, [p, -row]
        sub     dv, vv, u, lsl #16
        ldr     gb, [p, row]!
        subs    dv, dv, ee, lsl #16
        mov     u, bb, lsl #16
        add     t, u, gb, lsl #16
        add     vv, dv, t, lsl #1
        rsbmi   dv, dv, #0
        subs    t, u, gb, lsl #16
        rsbmi   t, t, #0
        add     dv, dv, t
        PICK
        mov     t, rg, lsl #16
        rsb     t, u, t, lsr #16        @ red - green
        strh    t, [cp, #4]!
        sub     u, rg, t
        str     u, [gp], #4

        /* ---- blue, one down and to the right: across */
        ldr     u, [p, #-4]
        ldr     hh, [p, #4]
        mov     t, gb, lsl #16
        rsb     vv, u, gb, lsl #1
        add     u, t, hh, lsl #16
        subs    dh, t, hh, lsl #16
        rsbmi   dh, dh, #0
        subs    vv, vv, hh
        add     hh, vv, u, lsl #1
        ldr     u, [p, row, lsl #1]
        rsbmi   vv, vv, #0
        add     dh, dh, vv
        /* and down */
        rsb     dv, bb, gb, lsl #1
        add     t, rg, ee
        subs    dv, dv, u
        add     vv, dv, t, lsl #1
        rsbmi   dv, dv, #0
        subs    t, rg, ee
        rsbmi   t, t, #0
        add     dv, dv, t
        PICK
        rsb     t, u, gb, lsr #16       @ blue - green
        strh    t, [cp, #42]
        sub     u, gb, t, lsl #16
        sub     p, p, row
        str     u, [gp, #32]
        tst     p, #31
        bne     2b

        ldr     r4, [sp, #4]
        add     p, p, row, lsl #1
        add     gp, gp, #40
        sub     p, p, #32
        subs    r4, r4, #1
        str     r4, [sp, #4]
        add     cp, cp, #8
        bne     2b

        /* keep the last rows for the tile below */
        add     sp, sp, #8
        ldmfd   sp!, {r3, r12}          @ (t, and where the columns go)
        ldr     lr, [r3, #T_GLINE]
        add     r0, r3, #(T_GREEN + 8 * 36 + 4) & 0xFC
        add     r0, r0, #(T_GREEN + 8 * 36 + 4) & 0xF00
        ldmia   r0, {r4-r11}
        stmia   lr!, {r4-r11}
        add     r0, r0, #36
        ldmia   r0, {r4-r11}
        stmia   lr, {r4-r11}
        ldr     lr, [r3, #T_CLINE]
        add     r0, r3, #(T_CHROMA + 4 * 40 + 4) & 0xFC
        add     r0, r0, #(T_CHROMA + 4 * 40 + 4) & 0xF00
        ldmia   r0, {r4-r11}
        stmia   lr!, {r4-r11}
        add     r0, r0, #40
        ldmia   r0, {r4-r11}
        stmia   lr, {r4-r11}
        /* and the last columns for the one on the right */
        add     r0, r3, #T_GREEN + 32
        ldr     r4, [r0], #36
        ldr     r5, [r0], #36
        ldr     r6, [r0], #36
        ldr     r7, [r0], #36
        ldr     r8, [r0], #36
        ldr     r9, [r0], #36
        ldr     r10, [r0], #36
        ldr     r11, [r0], #36
        ldr     r1, [r0], #36
        ldr     r2, [r0]
        stmia   r12!, {r4-r11}
        stmia   r12!, {r1, r2}
        add     r0, r3, #T_CHROMA + 32
        ldmia   r0, {r4, r5}
        add     r0, r0, #40
        ldmia   r0, {r6, r7}
        add     r0, r0, #40
        ldmia   r0, {r8, r9}
        add     r0, r0, #40
        stmia   r12!, {r4-r9}
        ldmia   r0, {r4, r5}
        add     r0, r0, #40
        ldmia   r0, {r6, r7}
        add     r0, r0, #40
        ldmia   r0, {r8, r9}
        nop
        stmia   r12, {r4-r9}
        ldmfd   sp!, {r4-r11, pc}
        .size   fb_tile_green_arm, . - fb_tile_green_arm

        .unreq  p
        .unreq  gp
        .unreq  cp
        .unreq  row
        .unreq  rg
        .unreq  hh
        .unreq  dh
        .unreq  bb
        .unreq  gb
        .unreq  ee
        .unreq  dv
        .unreq  vv
        .unreq  t
        .unreq  u

/* ------------------------------------------------------------------------
 * void fb_tile_render_arm(fb_tile *t, const uint32_t *upper,
 *                         const uint32_t *lower, const uint32_t *tint)
 *
 * First every group's color and brightness shift, then the brightness of
 * every pixel. The shifts wait in between in t->chroma, each in the place of
 * the entry that was just used for the last time.
 */
chp     .req r0                         @ chroma
gp      .req r1                         @ green
cp      .req r2                         @ color, out
ad      .req r3                         @ axis tables, one after the other
ag      .req r4
node    .req r5
sum     .req r6                         @ shift, adding up
nc      .req r7                         @ a node's color
fg      .req r8                         @ how far into the cell, 0..32
at      .req r9                         @ the cell's lowest corner
ns      .req r10                        @ a node's shift
acc     .req r11                        @ color, adding up
fr      .req r12
fb      .req lr

/* Between four corners of the cell, longest way first: f1 >= f2 >= f3. */
.macro  CELL    f1, f2, f3, step1, step2, m
        rsb     ns, \f1, #32
        ldr     nc, [at]
        sub     \f1, \f1, \f2
        ldr     sum, [at, #4]
        sub     \f2, \f2, \f3
        mul     acc, nc, ns
        smulbb  sum, sum, ns
        ldr     nc, [at, #\step1]
        ldr     ns, [at, #\step1 + 4]
        mla     acc, nc, \f1, acc
        smlabb  sum, ns, \f1, sum
        ldr     nc, [at, #\step1 + \step2]
        ldr     ns, [at, #\step1 + \step2 + 4]
        mla     acc, nc, \f2, acc
        smlabb  sum, ns, \f2, sum
        ldr     nc, [at, #2456]
        ldr     ns, [at, #2460]
        mla     acc, nc, \f3, acc
        smlabb  sum, ns, \f3, sum
        b       \m
.endm

/* Which of the six paths? Ends at \m. */
.macro  PATHS   m
        cmp     fg, fr
        blt     3f
        cmp     fr, fb
        blt     4f
        CELL    fg, fr, fb, 2312, 8, \m
4:      cmp     fg, fb
        blt     5f
        CELL    fg, fb, fr, 2312, 136, \m
5:      CELL    fb, fg, fr, 136, 2312, \m
3:      cmp     fg, fb
        blt     6f
        CELL    fr, fg, fb, 8, 2312, \m
6:      cmp     fr, fb
        blt     7f
        CELL    fr, fb, fg, 8, 136, \m
7:      CELL    fb, fr, fg, 136, 8, \m
.endm

/* The corner's address and the three fractions, from the axis entries. */
.macro  CORNER
        add     at, fg, fr
        add     at, at, fb
        add     at, at, fb, lsl #4
        mov     at, at, lsl #16
        mov     fg, fg, lsr #16
        mov     fr, fr, lsr #16
        mov     fb, fb, lsr #16
        add     at, node, at, lsr #16
.endm

        .global fb_tile_render_arm
        .type   fb_tile_render_arm, %function
        .balign 32
fb_tile_render_arm:
        stmfd   sp!, {r0-r11, lr}
        ldr     r12, [r0, #T_CLIP]
        ldr     cp, [r0, #T_C]
        ldr     node, [r0, #T_NODE]
        str     r12, [sp, #-16]!        @ [sp]: green nearly clipped; [sp, #4]: a spare
        add     lr, cp, #128
        str     lr, [sp, #12]           @ [sp, #12]: where cp will end
        sub     r3, r3, cp, lsl #1
        str     r3, [sp, #8]            @ [sp, #8]: tint, less twice where cp begins
        ldr     ad, [r0, #T_AXIS_D]
        add     gp, r0, #T_GREEN
        add     chp, r0, #T_CHROMA
        add     ag, ad, #4096

1:      ldr     r6, [chp]
        ldr     r8, [chp, #4]!
        ldr     r7, [chp, #36]
        ldr     lr, [sp, #8]
        ldr     r9, [chp, #40]
        add     r10, r8, r7
        ldr     lr, [lr, cp, lsl #1]    @ the grain in the colors
        add     r10, r10, r10, lsl #1   @ 3 (to the right + below)
        add     r10, r10, r6            @ + here
        add     r10, r10, r9            @ + right and below
        add     r10, r10, lr
        mov     r6, r6, lsr #16
        ldr     r11, [gp], #4
        mov     r7, r9, lsl #16
        ldr     r12, [gp, #32]
        add     r10, r10, r6, lsl #19   @ + 8 (red from here, blue from there)
        add     r10, r10, r7, lsr #13
        add     r11, r11, r12, lsl #16  @ the two greens
        mov     fr, r10, lsr #22
        mov     fb, r10, lsl #16
        ldr     fr, [ad, fr, lsl #2]
        mov     fb, fb, lsr #22
        mov     fg, r11, lsr #19
        ldr     fb, [ad, fb, lsl #2]
        ldr     r9, [sp]
        ldr     fg, [ag, fg, lsl #2]
        cmp     r11, r9
        bhs     20f
        CORNER
        PATHS   10f
10:     mov     nc, acc, lsl #16
        mov     nc, nc, asr #21
        mov     acc, acc, asr #21
        strh    nc, [cp], #2
        mov     sum, sum, asr #5
        strh    acc, [cp, #14]
        add     sum, sum, sum, lsl #16  @ the same for two pixels at once
        tst     cp, #15
        str     sum, [chp, #-4]
        bne     1b
        ldr     r12, [sp, #12]
        add     cp, cp, #16
        add     gp, gp, #40
        cmp     cp, r12
        add     chp, chp, #8
        blo     1b
        b       30f

        /* Green is about to clip: red and blue may know better. */
20:     mov     sum, r11, lsr #17
        sub     at, sum, r9, lsr #17    @ how far past the mark
        mov     nc, r10, lsl #16
        mov     nc, nc, asr #20         @ blue - green
        mov     r10, r10, asr #20       @ red - green
        cmp     nc, r10
        movlt   acc, nc
        movge   acc, r10
        cmp     acc, #0
        ble     25f
        cmp     at, #32
        movgt   at, #32
        mul     acc, at, acc
        mov     acc, acc, asr #5
        cmp     acc, #320
        movgt   acc, #320
        str     acc, [sp, #4]
        add     fg, sum, acc
        mov     fg, fg, lsr #2
        ldr     fg, [ag, fg, lsl #2]
        sub     fr, r10, acc
        mov     fr, fr, lsl #20
        mov     fr, fr, lsr #22
        ldr     fr, [ad, fr, lsl #2]
        sub     fb, nc, acc
        mov     fb, fb, lsl #20
        mov     fb, fb, lsr #22
        ldr     fb, [ad, fb, lsl #2]
        CORNER
        PATHS   24f
24:     ldr     nc, [sp, #4]
        add     sum, sum, nc, lsl #5
        b       10b
25:     CORNER
        PATHS   10b

        .unreq  chp
        .unreq  cp
        .unreq  ad
        .unreq  ag
        .unreq  node
        .unreq  sum
        .unreq  nc
        .unreq  fg
        .unreq  at
        .unreq  ns
        .unreq  acc
        .unreq  fr
        .unreq  fb

        /* ---- brightness, for two groups of four at a time. A word of grain is
         *      four dots in a row. The two layers are added up in one go: no
         *      byte of either is over 127. */
sh      .req r0
na      .req r2                         @ the upper layer, read downwards
yp      .req r3
tone    .req r4
mask    .req r5                         @ 0x1FFFE: a halfword's place, times two
nb      .req r12                        @ the lower one, read upwards
two     .req lr                         @ 0x00FF00FF
30:     add     sp, sp, #16
        ldmia   sp, {r0, na, nb}
        mov     r6, #4
        str     r6, [sp]                @ rows of groups to go
        add     gp, r0, #T_GREEN
        ldr     tone, [r0, #T_TONE]
        ldr     yp, [r0, #T_Y]
        add     sh, r0, #T_CHROMA
        mov     mask, #0x20000
        sub     mask, mask, #2
        mov     two, #0x00FF0000
        orr     two, two, #0x000000FF

31:     ldr     r6, [na], #4
        ldr     r7, [nb], #4
        ldr     r8, [sh], #4            @ the first group's shift
        ldr     r9, [gp], #4
        add     r6, r6, r7
        and     r7, two, r6
        add     r9, r9, r8
        add     r9, r9, r7, lsl #1
        and     r10, mask, r9, lsl #1
        and     r9, mask, r9, lsr #15
        ldrsh   r10, [tone, r10]
        ldrsh   r9, [tone, r9]
        ldr     r11, [sh], #4           @ the second one's
        ldr     r7, [gp], #4
        and     r6, two, r6, lsr #8
        add     r10, r10, r9, lsl #16
        str     r10, [yp], #4
        add     r7, r7, r11
        add     r7, r7, r6, lsl #1
        and     r10, mask, r7, lsl #1
        and     r7, mask, r7, lsr #15
        ldrsh   r10, [tone, r10]
        ldrsh   r7, [tone, r7]
        /* the row below */
        ldr     r6, [na, #12]
        ldr     r9, [nb, #-20]
        add     r10, r10, r7, lsl #16
        str     r10, [yp], #4
        add     r6, r6, r9
        ldr     r9, [gp, #28]
        and     r7, two, r6
        and     r6, two, r6, lsr #8
        add     r9, r9, r8
        add     r9, r9, r7, lsl #1
        ldr     r7, [gp, #32]
        and     r10, mask, r9, lsl #1
        and     r9, mask, r9, lsr #15
        ldrsh   r10, [tone, r10]
        ldrsh   r9, [tone, r9]
        add     r7, r7, r11
        add     r7, r7, r6, lsl #1
        add     r10, r10, r9, lsl #16
        str     r10, [yp, #24]
        and     r10, mask, r7, lsl #1
        and     r7, mask, r7, lsr #15
        ldrsh   r10, [tone, r10]
        ldrsh   r7, [tone, r7]
        ldr     r6, [sp]
        tst     yp, #31
        add     r10, r10, r7, lsl #16
        str     r10, [yp, #28]
        bne     31b
        subs    r6, r6, #1
        str     r6, [sp]
        add     sh, sh, #8
        add     gp, gp, #40
        add     na, na, #16
        sub     nb, nb, #48
        add     yp, yp, #32
        bne     31b
        add     sp, sp, #16
        ldmfd   sp!, {r4-r11, pc}
        .unreq  sh
        .unreq  gp
        .unreq  na
        .unreq  yp
        .unreq  tone
        .unreq  mask
        .unreq  nb
        .unreq  two
        .size   fb_tile_render_arm, . - fb_tile_render_arm
