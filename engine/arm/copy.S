/*
 * copy.S - moving whole cache lines, for ARM946E-S.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm
        .text
/* void fb_copy_arm(void *to, const void *from, uint32_t n) */
        .global fb_copy_arm
        .type   fb_copy_arm, %function
        .balign 32
fb_copy_arm:
        stmfd   sp!, {r4-r9, lr}
1:      ldmia   r1!, {r3-r9, r12}
        subs    r2, r2, #32
        stmia   r0!, {r3-r9, r12}
        bgt     1b
        ldmfd   sp!, {r4-r9, pc}
        .size   fb_copy_arm, . - fb_copy_arm
