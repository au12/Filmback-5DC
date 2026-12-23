/*
 * ljpeg.S - unpacking raw samples, for ARM946E-S.
 *
 * The same results as fb_run_c, fb_skip_c and fb_unstuff_c in ljpeg.c.
 *
 * The trick that makes it quick: the place in the stream is not counted.
 * A table entry is (difference << 20) + (bits used), and it is added whole
 * to the running sample. So the low 20 bits of the two running samples,
 * added together, are always the place in the stream.
 *
 * What costs time on this processor, and shaped the order below: a loaded
 * word can't be used by the very next instruction, a loaded halfword not by
 * the next two, and a shift by a register takes one cycle more.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm
        .text

/* ------------------------------------------------------------------------
 * void fb_run_arm(fb_bits *b, const fb_huff *h, uint16_t *out, int n,
 *                 const uint16_t *t0, const uint16_t *t1)
 */
table   .req r1                         @ h->fast
out     .req r2
left    .req r3
t0      .req r4
t1      .req r5
pa      .req r6                         @ sample << 20 | bits used
pb      .req r7
words   .req r8
mask    .req r9                         @ 0x7FC: nine bits, times four
buf     .req r10                        @ the next bits of the stream
e       .req r11                        @ table entry
v       .req r12

/* buf = the 32 bits at the present place. \fill is one instruction to put
 * where the third one goes. */
.macro  WINDOW fill:vararg
        add     lr, pa, pb
        and     e, lr, #31
        mov     lr, lr, lsl #12
        \fill
        mov     lr, lr, lsr #17
        add     lr, words, lr, lsl #2
        ldmia   lr, {r0, lr}
        mov     buf, r0, lsl e
        rsb     e, e, #32
        orr     buf, buf, lr, lsr e
.endm

/* One sample: its entry, the running sample, its table. The sample before
 * it is stored on the way, unless WINDOW did that. */
.macro  SAMPLE n, p, t, store=1
        and     e, mask, buf, lsr #21
        ldr     e, [table, e]
.if \store
        strh    v, [out], #2
.endif
        tst     e, #0x100
        bne     10\n\()f
        mov     buf, buf, lsl e
        add     \p, \p, e
20\n:   mov     v, \p, lsr #19
        ldrh    v, [\t, v]
.endm

/* A big difference: the code is there but not all its bits fitted. */
.macro  BIG     n, p
10\n:   and     r0, e, #0xFF
        add     \p, \p, r0
        str     e, [sp, #-4]!
        WINDOW
        ldr     e, [sp], #4
        mov     e, e, lsl #15
        mov     e, e, lsr #27           @ how many bits the difference has
        cmp     e, #31
        beq     30\n\()f
        rsb     lr, e, #32
        cmp     buf, #0                 @ first bit set: positive
        mov     r0, buf, lsr lr
        movpl   lr, #1
        subpl   r0, r0, lr, lsl e
        addpl   r0, r0, #1
        mov     buf, buf, lsl e
        add     \p, \p, e
        add     \p, \p, r0, lsl #20
        b       20\n\()b
30\n:   bl      long_code               @ hardly ever
        add     \p, \p, r0
        WINDOW
        b       20\n\()b
.endm

        .global fb_run_arm
        .type   fb_run_arm, %function
        .balign 32
fb_run_arm:
        stmfd   sp!, {r3-r11, lr}       @ r3 only to keep the stack even
        ldrd    t0, [sp, #40]
        subs    left, left, #6
        blt     8f
        stmfd   sp!, {r0, r1, r2, r3}   @ b and h, for later
        ldr     words, [r0]
        ldr     e, [r0, #4]             @ place, in bits
        ldrd    pa, [r0, #8]
        mov     v, e, lsr #5
        add     words, words, v, lsl #2
        and     e, e, #31
        orr     pa, pa, e
        str     words, [sp, #8]
        mov     mask, #0x7F0
        orr     mask, mask, #0x00C
        ldrh    v, [out, #-2]!          @ nothing to store the first time

        /* six samples a turn: three from each look at the stream */
1:      WINDOW  strh v, [out], #2
        SAMPLE  1, pa, t0, 0
        SAMPLE  2, pb, t1
        SAMPLE  3, pa, t0
        WINDOW  strh v, [out], #2
        SAMPLE  4, pb, t1, 0
        SAMPLE  5, pa, t0
        SAMPLE  6, pb, t1
        subs    left, left, #6
        bge     1b
        strh    v, [out], #2

        ldmfd   sp!, {r0, r1, words, lr}
        add     e, pa, pb               @ write the place back
        mov     e, e, lsl #12
        mov     e, e, lsr #12
        ldr     v, [r0]
        sub     v, words, v
        add     e, e, v, lsl #3
        str     e, [r0, #4]
        mov     pa, pa, lsr #20
        mov     pb, pb, lsr #20
        mov     pa, pa, lsl #20
        mov     pb, pb, lsl #20
        strd    pa, [r0, #8]
8:      adds    left, left, #6          @ up to four more, the plain way
        beq     9f
        strd    t0, [sp, #-8]!
        bl      fb_run_c
        add     sp, sp, #8
9:      ldmfd   sp!, {r3-r11, pc}

        BIG     1, pa
        BIG     2, pb
        BIG     3, pa
        BIG     4, pb
        BIG     5, pa
        BIG     6, pb

/* A code longer than nine bits, or none at all: ask fb_long_code.
 * Returns difference << 20 + bits used in r0. Keeps everything else. */
long_code:
        stmfd   sp!, {r1-r4, v, lr}     @ sp is now 24 below b, h
        ldr     r0, [sp, #24]
        add     lr, pa, pb
        mov     lr, lr, lsl #12
        ldr     v, [r0]
        sub     v, words, v
        mov     v, v, lsl #3
        add     r4, v, lr, lsr #12
        str     r4, [r0, #4]
        ldr     r1, [sp, #28]
        bl      fb_long_code
        ldr     v, [sp, #24]
        ldr     v, [v, #4]
        sub     v, v, r4
        add     r0, r0, v
        ldmfd   sp!, {r1-r4, v, pc}
        .size   fb_run_arm, . - fb_run_arm
        .unreq  t0
        .unreq  t1
        .unreq  pa
        .unreq  pb
        .unreq  mask
        .unreq  e
        .unreq  v
        .unreq  out
        .unreq  left

/* ------------------------------------------------------------------------
 * void fb_skip_arm(fb_bits *b, const fb_huff *h, int n)
 *
 * Only the lengths, two samples to a look: the first can't be longer than
 * 21 bits, so 32 always hold enough of the second to tell its length.
 */
pos     .req r3
n       .req r2
        .global fb_skip_arm
        .type   fb_skip_arm, %function
        .balign 32
fb_skip_arm:
        stmfd   sp!, {r4-r10, lr}
        add     table, r1, #2048        @ h->len
        ldr     words, [r0]
        ldr     pos, [r0, #4]
        mov     r4, pos, lsr #5
        subs    n, n, #1
        blt     3f
        beq     2f
        add     r4, words, r4, lsl #2
        ldmia   r4, {r6, r7}
        and     r5, pos, #31
        rsb     r9, r5, #32
1:
.rept 2
        mov     buf, r6, lsl r5
        orr     buf, buf, r7, lsr r9
        ldrb    r12, [table, buf, lsr #23]
        subs    n, n, #2
        nop
        mov     buf, buf, lsl r12
        add     pos, pos, r12
        ldrb    r12, [table, buf, lsr #23]
        ble     4f
        nop
        add     pos, pos, r12
        and     r5, pos, #31
        mov     r4, pos, lsr #5
        add     r4, words, r4, lsl #2
        ldmia   r4, {r6, r7}
        rsb     r9, r5, #32
.endr
        b       1b
4:      add     pos, pos, r12
        blt     3f
2:      mov     r4, pos, lsr #5         @ an odd one out
        add     r4, words, r4, lsl #2
        ldmia   r4, {r6, r7}
        and     r5, pos, #31
        mov     buf, r6, lsl r5
        rsb     r5, r5, #32
        orr     buf, buf, r7, lsr r5
        ldrb    r12, [table, buf, lsr #23]
        add     pos, pos, r12
3:      str     pos, [r0, #4]
        ldmfd   sp!, {r4-r10, pc}
        .size   fb_skip_arm, . - fb_skip_arm
        .unreq  pos
        .unreq  n
        .unreq  table
        .unreq  words
        .unreq  buf

/* ------------------------------------------------------------------------
 * uint32_t fb_unstuff_arm(uint32_t *acc, uint32_t nacc, const uint32_t *src,
 *                         uint32_t nwords, uint32_t *dst)
 *
 * Four words at a time while none of the sixteen bytes is 0xFF. One loop
 * for each number of bits left over, because a shift by a constant is free.
 */
src     .req r2
count   .req r3
dst     .req r4
ones    .req r5                         @ 0x01010101
half    .req r6                         @ 0x00FF00FF
x0      .req r7
x1      .req r8
x2      .req r9
x3      .req r10
carry   .req r11
t       .req r12
u       .req lr

.macro  FF_TEST x, first=0              @ u: top bit set for each 0xFF
        mvn     t, \x
        sub     t, t, ones
.if \first
        and     u, t, \x
.else
        and     t, t, \x
        orr     u, u, t
.endif
.endm

.macro  SWAP    x                       @ the bytes the other way round
        and     t, half, \x
        and     \x, half, \x, ror #24
        orr     \x, \x, t, ror #8
.endm

.macro  JOIN    k, x                    @ \k bits came from the word before
.if \k
        orr     u, carry, \x, lsr #\k
        mov     carry, \x, lsl #(32 - \k)
        mov     \x, u
.endif
.endm

.macro  LOOP    k
        .balign 32
5\k\():
        subs    count, count, #4
        blt     6f
        ldmia   src, {x0, x1, x2, x3}
        FF_TEST x0, 1
        FF_TEST x1
        FF_TEST x2
        FF_TEST x3
        tst     u, ones, lsl #7         @ 0x80808080
        bne     6f
        add     src, src, #16
        SWAP    x0
        SWAP    x1
        SWAP    x2
        SWAP    x3
        JOIN    \k, x0
        JOIN    \k, x1
        JOIN    \k, x2
        JOIN    \k, x3
        stmia   dst!, {x0, x1, x2, x3}
        b       5\k\()b
6:      add     count, count, #4        @ one at a time to the 0xFF
7:      subs    count, count, #1
        blt     9f
        ldr     x0, [src], #4
        nop
        FF_TEST x0, 1
        tst     u, ones, lsl #7
        bne     9f
        SWAP    x0
        JOIN    \k, x0
        str     x0, [dst], #4
        b       7b
.endm

        .global fb_unstuff_arm
        .type   fb_unstuff_arm, %function
        .balign 32
fb_unstuff_arm:
        stmfd   sp!, {r0, r4-r11, lr}
        ldr     dst, [sp, #40]
        ldr     carry, [r0]
        str     dst, [sp, #-4]!
        mov     ones, #1
        orr     ones, ones, ones, lsl #8
        orr     ones, ones, ones, lsl #16
        mov     half, #0xFF
        orr     half, half, half, lsl #16
        cmp     r1, #8
        beq     58f
        cmp     r1, #16
        beq     516f
        cmp     r1, #24
        beq     524f
        LOOP    0
        LOOP    8
        LOOP    16
        LOOP    24
9:      ldmfd   sp!, {r1, r2}           @ where dst began; &acc
        sub     r0, dst, r1
        mov     r0, r0, lsr #2
        str     carry, [r2]
        ldmfd   sp!, {r4-r11, pc}
        .size   fb_unstuff_arm, . - fb_unstuff_arm
