/*
 * glow.S - light on top of light, for ARM946E-S.
 *
 * The same results as fb_tile_glow_c in glow.c.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm
        .section .text.fb_render, "ax", %progbits

        .equ    T_GREEN,  40
        .equ    T_CHROMA, 400

/* ------------------------------------------------------------------------
 * void fb_tile_glow_arm(fb_tile *t, const int32_t f[4][3],
 *                       const int32_t rb[2], const int32_t *add)
 *
 * All that matters sits in the upper half of a word. For a sample in the
 * lower half that takes a shift, which is free.
 */
gp      .req r0                         @ green
cp      .req r1                         @ red - green, blue - green
glow    .req r2
gains   .req r3
step    .req r4
red     .req r5
blue    .req r6
u       .req r7                         @ two greens
v       .req r8                         @ and the two below
k       .req r9
e       .req r10
q       .req r11
c       .req r12
left    .req lr

/* \x: how far the glow is above a sample, with the flags for it. Then: how
 * much that adds. */
.macro  GAIN    x
        movmi   \x, #0
        mov     \x, \x, lsr #19
        ldr     \x, [gains, \x, lsl #2]
.endm

        .global fb_tile_glow_arm
        .type   fb_tile_glow_arm, %function
        .balign 32
fb_tile_glow_arm:
        stmfd   sp!, {r1, r4-r11, lr}   @ [sp]: f, and where in it
        ldmia   r2, {red, blue}
        add     cp, gp, #T_CHROMA + 40
        add     gp, gp, #T_GREEN + 76
        mov     left, #4                @ rows; the top bits count groups

1:      ldr     k, [sp]
        ldr     glow, [k], #4
        ldr     step, [k], #4
        str     k, [sp]
2:      ldr     u, [gp]
        ldr     c, [cp, #4]!
        subs    k, glow, u, lsl #16     @ the first sample
        sub     q, k, c                 @ and red there
        GAIN    k
        adds    q, q, red
        GAIN    q
        subs    e, glow, u              @ the one to its right
        add     u, u, k
        sub     q, q, k
        GAIN    e
        add     c, c, q, lsl #16
        ldr     v, [gp, #36]
        str     c, [cp]
        add     u, u, e, lsl #16
        subs    k, glow, v, lsl #16     @ below
        str     u, [gp], #4
        GAIN    k
        ldr     c, [cp, #44]
        subs    e, glow, v              @ and the last
        add     v, v, k
        sub     q, e, c, lsl #16        @ with blue there
        GAIN    e
        adds    q, q, blue
        GAIN    q
        add     v, v, e, lsl #16
        str     v, [gp, #32]
        add     c, c, q
        sub     c, c, e
        strh    c, [cp, #44]
        add     glow, glow, step
        adds    left, left, #0x40000000
        bcc     2b
        tst     left, #0x100            @ which half was it?
        bne     3f
        ldr     k, [sp]
        orr     left, left, #0x100
        ldr     e, [k], #4
        str     k, [sp]
        sub     k, e, step              @ across the middle
        add     glow, glow, k, asr #1
        mov     step, e
        b       2b
3:      add     gp, gp, #40
        add     cp, cp, #8
        sub     left, left, #0x100
        subs    left, left, #1
        bne     1b
        ldmfd   sp!, {r1, r4-r11, pc}
        .size   fb_tile_glow_arm, . - fb_tile_glow_arm
