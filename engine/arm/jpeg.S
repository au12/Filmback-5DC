/*
 * jpeg.S - the transform and the coder, for ARM946E-S.
 *
 * The same results as fb_dct_c and fb_huff_c in jpeg.c.
 *
 * Two columns, then two rows, go through the transform at once, one in each
 * half of a register: additions do both, and the multiply instructions can
 * take either half. The second pass is written out in full so that every
 * value's place in the file is a constant.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm
        .section .text.fb_print, "ax", %progbits

        /* sqrt(2) cos(k pi / 16) x 2^14, two to a word */
        .equ    K26,     8867 << 16 | 21407
        .equ    K13,     19266 << 16 | 22725
        .equ    K57,     4520 << 16 | 12873
        .equ    KN,      0xCDB7A73B     /* -12873 << 16 | (-22725 & 0xFFFF) */

        .equ    B_COEF,  0              /* fb_block, in fb_int.h */
        .equ    B_RECIP, 128
        .equ    B_TMP,   256
        .equ    B_MASK,  384

x0      .req r2
x1      .req r3
x2      .req r4
x3      .req r5
x4      .req r6
x5      .req r7
x6      .req r8
x7      .req r9

/* a, b = a + b, a - b */
.macro  BUTTERFLY a, b
        add     \a, \a, \b
        sub     \b, \a, \b, lsl #1
.endm

/* Afterwards x0 and x1 are values 0 and 4, x3 and x2 (e3, e2 in jpeg.c)
 * make up 2 and 6, and x7, x6, x5, x4 (d0 to d3) make up the odd ones. */
.macro  BUTTERFLIES
        BUTTERFLY x0, x7
        BUTTERFLY x1, x6
        BUTTERFLY x2, x5
        BUTTERFLY x3, x4
        BUTTERFLY x0, x3
        BUTTERFLY x1, x2
        BUTTERFLY x0, x1
.endm

/* ------------------------------------------------------------------------
 * void fb_dct_arm(const int16_t *in, fb_block *b, int quiet)
 */
        .balign 32
        .global fb_dct_arm
        .type   fb_dct_arm, %function
fb_dct_arm:
        stmfd   sp!, {r2, r4-r11, lr}
        add     r1, r1, #B_TMP

        /* ---- down the columns, two at a time */
in      .req r0
out     .req r1
k26     .req r10                        @ C2 in the low half, C6 in the high
k13     .req r11                        @ C1, C3
k57     .req r12                        @ C5, C7
kn      .req lr                         @ -C1, -C5; a spare until then
        ldr     k26, =K26
        ldr     k13, =K13
        ldr     k57, =K57

/* Put a and b away as value \v of the two columns. */
.macro  STORE   v, a, b
        mov     \a, \a, asr #15
        strh    \a, [out, #((\v) >> 1) * 32 + ((\v) & 1) * 2]
        mov     \b, \b, asr #15
        strh    \b, [out, #((\v) >> 1) * 32 + ((\v) & 1) * 2 + 4]
.endm

1:      ldr     x0, [in], #4
        ldr     x1, [in, #28]
        ldr     x2, [in, #60]
        ldr     x3, [in, #92]
        ldr     x4, [in, #124]
        ldr     x5, [in, #156]
        ldr     x6, [in, #188]
        ldr     x7, [in, #220]
        nop
        BUTTERFLIES
        mov     lr, x0, asr #17         @ 0
        mov     x0, x0, lsl #16
        strh    lr, [out, #4]
        mov     lr, x1, asr #17         @ 4
        mov     x0, x0, asr #17
        mov     x1, x1, lsl #16
        strh    x0, [out]
        mov     x1, x1, asr #17
        strh    lr, [out, #68]
        strh    x1, [out, #64]
        smulbb  x0, x3, k26             @ 2: C2 e3 + C6 e2
        smultb  x1, x3, k26
        smlabt  x0, x2, k26, x0
        smlatt  x1, x2, k26, x1
        rsb     x2, x2, #0
        STORE   2, x0, x1
        smulbt  x0, x3, k26             @ 6: C6 e3 - C2 e2
        smultt  x1, x3, k26
        smlabb  x0, x2, k26, x0
        smlatb  x1, x2, k26, x1
        ldr     kn, =KN
        STORE   6, x0, x1
        smulbb  x0, x7, k13             @ 1: C1 d0 + C3 d1 + C5 d2 + C7 d3
        smultb  x1, x7, k13
        smlabt  x0, x6, k13, x0
        smlatt  x1, x6, k13, x1
        smlabb  x0, x5, k57, x0
        smlatb  x1, x5, k57, x1
        smlabt  x0, x4, k57, x0
        smlatt  x1, x4, k57, x1
        rsb     x6, x6, #0
        STORE   1, x0, x1
        smulbt  x2, x7, k13             @ 3: C3 d0 - C7 d1 - C1 d2 - C5 d3
        smultt  x3, x7, k13
        smlabt  x2, x6, k57, x2
        smlatt  x3, x6, k57, x3
        smlabb  x2, x5, kn, x2
        smlatb  x3, x5, kn, x3
        smlabt  x2, x4, kn, x2
        smlatt  x3, x4, kn, x3
        smulbb  x0, x7, k57             @ 5: C5 d0 - C1 d1 + C7 d2 + C3 d3
        smultb  x1, x7, k57
        STORE   3, x2, x3
        smlabb  x0, x6, k13, x0
        smlatb  x1, x6, k13, x1
        smlabt  x0, x5, k57, x0
        smlatt  x1, x5, k57, x1
        smlabt  x0, x4, k13, x0
        smlatt  x1, x4, k13, x1
        smulbt  x2, x7, k57             @ 7: C7 d0 - C5 d1 + C3 d2 - C1 d3
        smultt  x3, x7, k57
        STORE   5, x0, x1
        smlabb  x2, x6, k57, x2
        smlatb  x3, x6, k57, x3
        smlabt  x2, x5, k13, x2
        smlatt  x3, x5, k13, x3
        smlabb  x2, x4, kn, x2
        smlatb  x3, x4, kn, x3
        tst     in, #15
        STORE   7, x2, x3
        add     out, out, #8
        bne     1b

        .unreq  in
        .unreq  out
        .unreq  k26
        .unreq  k13
        .unreq  k57
        .unreq  kn

        /* ---- along the rows, two at a time, and into steps */
blk     .req r0
m1      .req r1                         @ the later half of the mask
half    .req r10                        @ 65536, for rounding
m0      .req r11
        sub     blk, r1, #B_TMP + 32
        mov     m0, #0
        mov     m1, #0
        mov     half, #65536

/* \a is a finished value: if it isn't zero keep it and mark its place. */
.macro  KEEP    a, z
        movs    \a, \a, asr #17
        strhne  \a, [blk, #2 * (\z)]
.if (\z) < 32
        orrne   m0, m0, #1 << (31 - (\z))
.else
        orrne   m1, m1, #1 << (63 - (\z))
.endif
.endm

/* Two finished sums, times their 1/step. */
.macro  STEP    a, b, r, za, zb
        smlawb  \a, \a, \r, half
        smlawt  \b, \b, \r, half
        KEEP    \a, \za
        KEEP    \b, \zb
.endm

/* Rows 2 i and 2 i + 1, and where each of their values goes in the file. */
.macro  ROWS    i, a0,a1,a2,a3,a4,a5,a6,a7, b0,b1,b2,b3,b4,b5,b6,b7
        add     r12, blk, #B_TMP + 32 * \i
        ldmia   r12, {x0-x7}
        ldr     r12, [blk, #B_RECIP + 32 * \i]
        BUTTERFLIES
        smlabb  lr, x0, r12, half       @ 0 and 4 need no multiplying first
        smlatt  x0, x0, r12, half
        ldr     r12, [blk, #B_RECIP + 32 * \i + 16]
        KEEP    lr, \a0
        KEEP    x0, \b0
        smlabb  lr, x1, r12, half
        smlatt  x1, x1, r12, half
        ldr     r12, =K26
        KEEP    lr, \a4
        KEEP    x1, \b4

        ldr     lr, [blk, #B_RECIP + 32 * \i + 8]
        smulbb  x0, x3, r12             @ 2
        smultb  x1, x3, r12
        smlabt  x0, x2, r12, x0
        smlatt  x1, x2, r12, x1
        rsb     x2, x2, #0
        STEP    x0, x1, lr, \a2, \b2
        ldr     lr, [blk, #B_RECIP + 32 * \i + 24]
        smulbt  x0, x3, r12             @ 6
        smultt  x1, x3, r12
        smlabb  x0, x2, r12, x0
        smlatb  x1, x2, r12, x1
        ldr     r12, =K13
        STEP    x0, x1, lr, \a6, \b6

        ldr     lr, =K57
        ldr     x2, [blk, #B_RECIP + 32 * \i + 4]
        smulbb  x0, x7, r12             @ 1
        smultb  x1, x7, r12
        smlabt  x0, x6, r12, x0
        smlatt  x1, x6, r12, x1
        smlabb  x0, x5, lr, x0
        smlatb  x1, x5, lr, x1
        smlabt  x0, x4, lr, x0
        smlatt  x1, x4, lr, x1
        ldr     x3, =KN
        rsb     x6, x6, #0
        STEP    x0, x1, x2, \a1, \b1
        smulbt  x0, x7, r12             @ 3
        smultt  x1, x7, r12
        smlabt  x0, x6, lr, x0
        smlatt  x1, x6, lr, x1
        smlabb  x0, x5, x3, x0
        smlatb  x1, x5, x3, x1
        ldr     x2, [blk, #B_RECIP + 32 * \i + 12]
        smlabt  x0, x4, x3, x0
        smlatt  x1, x4, x3, x1
        STEP    x0, x1, x2, \a3, \b3
        smulbb  x0, x7, lr              @ 5
        smultb  x1, x7, lr
        smlabb  x0, x6, r12, x0
        smlatb  x1, x6, r12, x1
        smlabt  x0, x5, lr, x0
        smlatt  x1, x5, lr, x1
        ldr     x2, [blk, #B_RECIP + 32 * \i + 20]
        smlabt  x0, x4, r12, x0
        smlatt  x1, x4, r12, x1
        STEP    x0, x1, x2, \a5, \b5
        smulbt  x0, x7, lr              @ 7
        smultt  x1, x7, lr
        smlabb  x0, x6, lr, x0
        smlatb  x1, x6, lr, x1
        smlabt  x0, x5, r12, x0
        smlatt  x1, x5, r12, x1
        ldr     x2, [blk, #B_RECIP + 32 * \i + 28]
        smlabb  x0, x4, x3, x0
        smlatb  x1, x4, x3, x1
        STEP    x0, x1, x2, \a7, \b7
.endm

/* If everything in rows 2 i and 2 i + 1 is within 64 of zero, nothing will
 * come of them: go to \next. */
.macro  QUIET   i, next
        add     r12, blk, #B_TMP + 32 * \i
        ldmia   r12, {x0-x7}
        mov     r12, #0x00400000
        orr     r12, r12, #0x00000040
        add     x0, x0, r12
        add     x1, x1, r12
        orr     x0, x0, x1
        add     x2, x2, r12
        orr     x0, x0, x2
        add     x3, x3, r12
        orr     x0, x0, x3
        add     x4, x4, r12
        orr     x0, x0, x4
        add     x5, x5, r12
        orr     x0, x0, x5
        add     x6, x6, r12
        orr     x0, x0, x6
        add     x7, x7, r12
        orr     x0, x0, x7
        mvn     r12, #0x007F0000
        bic     r12, r12, #0x0000007F
        tst     x0, r12
        beq     \next
.endm

        ROWS    0,  0, 1, 5, 6,14,15,27,28,   2, 4, 7,13,16,26,29,42
        ROWS    1,  3, 8,12,17,25,30,41,43,   9,11,18,24,31,40,44,53
        ldr     r12, [sp]
        nop
        cmp     r12, #0
        beq     5f
        QUIET   2, 6f
5:      ROWS    2, 10,19,23,32,39,45,52,54,  20,22,33,38,46,51,55,60
6:      ldr     r12, [sp]
        nop
        cmp     r12, #0
        beq     7f
        QUIET   3, 8f
7:      ROWS    3, 21,34,37,47,50,56,59,61,  35,36,48,49,57,58,62,63

8:      str     m0, [blk, #B_MASK]
        str     m1, [blk, #B_MASK + 4]
        ldmfd   sp!, {r2, r4-r11, pc}
        .ltorg
        .size   fb_dct_arm, . - fb_dct_arm
        .unreq  blk
        .unreq  m1
        .unreq  half
        .unreq  m0

/* ------------------------------------------------------------------------
 * void fb_huff_arm(fb_out *o, const fb_block *b, int *dc,
 *                  const fb_codes *dcc, const fb_codes *acc)
 *
 * The mask says where the next value is: count its leading zeros, and that
 * is also the run of zeros the code needs to know.
 */
        .equ    C_SMALL, 1024           /* fb_codes */

wp      .req r0                         @ where the file is written
cf      .req r1                         @ the next value
ones    .req r2                         @ 0x01010101
tab     .req r3                         @ codes for small values
bits    .req r4                         @ waiting to be written, from the top
room    .req r5                         @ how many more fit
m       .req r6                         @ this half of the mask
m1      .req r7                         @ the other
n       .req r8                         @ zeros before the value
v       .req r9
e       .req r10                        @ code << 5 | length
t0      .req r11
t1      .req r12

/* Add code e to the file, then go to \next. */
.macro  EMIT    next
        and     t0, e, #31
        mov     e, e, lsr #5
        subs    room, room, t0
        orrgt   bits, bits, e, lsl room
        blle    flush
        b       \next
.endm

        .balign 32
        .global fb_huff_arm
        .type   fb_huff_arm, %function
fb_huff_arm:
        stmfd   sp!, {r0, r1, r4-r11, lr}
        ldr     m, [r1, #B_MASK]
        ldr     m1, [r1, #B_MASK + 4]
        ldrsh   v, [r1], #2
        ldr     e, [r2]
        movs    m, m, lsl #1            @ carry: is the first value there?
        movcc   v, #0
        str     v, [r2]
        subs    v, v, e                 @ coded as the change since last time
        ldr     ones, =0x01010101
        movpl   t0, v
        rsbmi   t0, v, #0
        clz     t0, t0
        rsb     t0, t0, #32             @ how many bits it takes
        ldr     e, [r3, t0, lsl #2]
        ldr     tab, [sp, #44]
        ldmia   r0, {r0, bits, room}
        movmi   t1, #1                  @ below zero: + 2^bits - 1
        addmi   v, v, t1, lsl t0
        submi   v, v, #1
        add     e, e, v, lsl #5
        add     tab, tab, #C_SMALL
        EMIT    3f

1:      clz     n, m
        add     cf, cf, n, lsl #1
        ldrsh   v, [cf], #2
        mov     m, m, lsl n
2:      mov     m, m, lsl #1
        add     t0, v, #8               @ from -8 to 7, and fewer than 16
        orr     e, t0, n                @ zeros: one look does it
        cmp     e, #15
        bhi     5f
        add     e, n, t0, lsl #4
        ldr     e, [tab, e, lsl #2]
        cmp     m, #0                   @ (for later: is this the last?)
        and     t0, e, #31
        mov     e, e, lsr #5
        sub     room, room, t0
        beq     4f
        cmp     room, #0
        orrgt   bits, bits, e, lsl room
        bgt     1b
        adr     lr, 1b
        b       flush
4:      cmp     room, #0
        orrgt   bits, bits, e, lsl room
        blle    flush
        b       33f
3:      cmp     m, #0
        bne     1b
33:

        cmp     m1, #0
        beq     7f
        /* on to the second half; zeros left over from the first count */
        ldr     t1, [sp, #4]
        mov     m, m1
        mov     m1, #0
        add     t1, t1, #64
        sub     t0, t1, cf
        clz     n, m
        add     cf, t1, n, lsl #1
        ldrsh   v, [cf], #2
        mov     m, m, lsl n
        add     n, n, t0, lsr #1
        b       2b

5:      cmp     n, #15
        bls     6f
        ldr     e, [tab, #0xF0 * 4 - C_SMALL]   @ sixteen zeros
        sub     n, n, #16
        mov     m, m, lsr #1            @ (2: shifts it again)
        ldr     t0, [sp, #4]
        EMIT    51f
51:     b       2b
6:      cmp     v, #0                   @ a large value
        movge   t0, v
        rsblt   t0, v, #0
        clz     t0, t0
        rsb     t0, t0, #32
        movlt   t1, #1
        addlt   v, v, t1, lsl t0
        sublt   v, v, #1
        add     e, t0, n, lsl #4
        sub     t1, tab, #C_SMALL
        ldr     e, [t1, e, lsl #2]
        nop
        add     e, e, v, lsl #5
        EMIT    3b

7:      ldr     t0, [sp, #4]            @ anything left? then say: the rest is zero
        add     t0, t0, #128
        cmp     cf, t0
        beq     8f
        ldr     e, [tab, #-C_SMALL]
        nop
        EMIT    8f
8:      ldr     t0, [sp]
        stmia   t0, {wp, bits, room}
        ldmfd   sp!, {r0, r1, r4-r11, pc}

        /* room <= 0: 32 bits are ready to be written */
flush:  rsb     t0, room, #0
        orr     bits, bits, e, lsr t0
        add     room, room, #32
        mvn     t0, bits
        sub     t0, t0, ones
        and     t0, t0, bits
        tst     t0, ones, lsl #7        @ a byte of 0xFF needs a zero after it
        bne     91f
        mov     t0, bits, lsr #24
        strb    t0, [wp], #1
        mov     t0, bits, lsr #16
        strb    t0, [wp], #1
        mov     t0, bits, lsr #8
        strb    t0, [wp], #1
        strb    bits, [wp], #1
        mov     bits, e, lsl room
        mov     pc, lr
91:     mov     t1, #4
92:     mov     bits, bits, ror #24
        and     t0, bits, #0xFF
        strb    t0, [wp], #1
        cmp     t0, #0xFF
        moveq   t0, #0
        strbeq  t0, [wp], #1
        subs    t1, t1, #1
        bne     92b
        mov     bits, e, lsl room
        mov     pc, lr
        .ltorg
        .size   fb_huff_arm, . - fb_huff_arm
