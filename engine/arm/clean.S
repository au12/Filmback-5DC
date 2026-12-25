/*
 * clean.S - the quick look for hot pixels, and evening out specks of color,
 * for ARM946E-S.
 *
 * The same results as fb_spot_look_c and fb_tile_calm_c in clean.c.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm
        .section .text.fb_render, "ax", %progbits

        .equ    ROW,      4640 * 2      /* FB_STRIDE, in bytes */
        .equ    T_CLINE,  28
        .equ    T_CHROMA, 400
        .equ    T_LEFT,   640

/* ------------------------------------------------------------------------
 * uint32_t fb_spot_look_arm(const uint16_t *at, int pairs, const uint32_t over[2])
 *
 * Two samples to a word. A step from one word to the next, less the step
 * after it, is large where the word between stands out.
 */
at      .req r0
pairs   .req r1
over1   .req r2                         @ for the upper row of a pair
over2   .req r3                         @ and for the lower one
hit     .req r11
found   .req r12
bit     .req lr

/* \b against its neighbors: \d is the step up to it, and \c the word after it.
 * Leaves the step from \b to \c in \e. */
.macro  LOOK    b, c, d, e, t, over
        sub     \e, \c, \b
        sub     \t, \d, \e
        add     \t, \t, \over
        orr     hit, hit, \t
.endm

/* One row, and on to the next. */
.macro  LOOKROW over
        ldmia   at!, {r4-r8}            @ the word before, and four
        sub     r9, r5, r4
        LOOK    r5, r6, r9, r4, r10, \over
        LOOK    r6, r7, r4, r9, r10, \over
        LOOK    r7, r8, r9, r4, r10, \over
        ldmia   at, {r5-r7, r9, r10}    @ four more, and the word after
        add     at, at, #(ROW - 20) & 0xFF00
        add     at, at, #(ROW - 20) & 0xFF
        sub     r5, r5, r8              @ the step after r8, which is left over
        sub     r4, r4, r5
        add     r4, r4, \over
        orr     hit, hit, r4
        add     r8, r8, r5              @ the word itself again
        LOOK    r8, r6, r5, r4, r8, \over
        LOOK    r6, r7, r4, r5, r8, \over
        LOOK    r7, r9, r5, r4, r8, \over
        LOOK    r9, r10, r4, r5, r8, \over
.endm

        .global fb_spot_look_arm
        .type   fb_spot_look_arm, %function
        .balign 32
fb_spot_look_arm:
        stmfd   sp!, {r4-r11, lr}
        ldmia   r2, {over1, over2}
        mov     found, #0
        mov     bit, #1
        sub     at, at, #4
1:      mov     hit, #0
        LOOKROW over1
        LOOKROW over2
        mov     r4, #0x80
        orr     r4, r4, r4, lsl #16     @ 0x00800080
        tst     hit, r4, lsl #8
        orrne   found, found, bit
        subs    pairs, pairs, #1
        mov     bit, bit, lsl #1
        bne     1b
        mov     r0, found
        ldmfd   sp!, {r4-r11, pc}
        .size   fb_spot_look_arm, . - fb_spot_look_arm
        .unreq  at
        .unreq  pairs
        .unreq  over1
        .unreq  over2
        .unreq  hit
        .unreq  found
        .unreq  bit

/* ------------------------------------------------------------------------
 * void fb_tile_calm_arm(fb_tile *t, int half, uint32_t pull)
 */
c       .req r0
left    .req r1                         @ where the last column goes
row     .req r2
mid     .req r3                         @ no pull at all, in both halves
off     .req r4                         @ what is set where it is too much
keep    .req r5                         @ 0x1FFF1FFF
back    .req r6
top     .req r7                         @ the most there can be
l       .req r8                         @ the word to the left, done
v       .req r9
d       .req r10
u       .req r11                        @ the word above, done

.macro  CALM
        ldr     v, [c, #4]!
        ldr     u, [c, #-40]
        add     d, l, mid
        sub     d, d, v, lsl #1
        add     d, d, u
        tst     d, off
        blne    8f
        add     d, d, d, lsl #1
        and     d, keep, d, lsr #3
        add     l, v, d
        sub     l, l, back
        str     l, [c]
.endm

        .global fb_tile_calm_arm
        .type   fb_tile_calm_arm, %function
        .balign 32
fb_tile_calm_arm:
        stmfd   sp!, {r0, r4-r11, lr}
        cmp     r1, #0
        add     left, r0, #T_LEFT + 48
        addne   left, left, #88
        mov     top, r2, lsl #1
        sub     top, top, #1
        orr     off, top, top, lsl #16
        mvn     off, off
        add     mid, r2, #1
        orr     mid, mid, mid, lsl #16
        add     back, r2, r2, lsl #1
        mov     back, back, lsr #3
        orr     back, back, back, lsl #16
        mvn     keep, #0xE0000000
        bic     keep, keep, #0x0000E000
        mov     row, #4
        add     c, r0, #T_CHROMA + 40 - 8       @ the end of the row before
1:      ldr     l, [c, #8]!
.rept 8
        CALM
.endr
        str     l, [left], #8
        subs    row, row, #1
        bne     1b

        /* the last row, for the tile below */
        ldr     r12, [sp], #4
        sub     c, c, #28
        ldmia   c, {r4-r11}
        ldr     r12, [r12, #T_CLINE]
        stmia   r12, {r4-r11}
        ldmfd   sp!, {r4-r11, pc}

        /* Too much in one half or in both: no more than top, no less than 0. */
8:      mov     u, d, asr #16
        mov     d, d, lsl #16
        movs    d, d, asr #16
        movmi   d, #0
        cmp     d, top
        movgt   d, top
        cmp     u, #0
        movmi   u, #0
        cmp     u, top
        movgt   u, top
        orr     d, d, u, lsl #16
        mov     pc, lr
        .size   fb_tile_calm_arm, . - fb_tile_calm_arm
