/*
 * start.S - the first instructions of Filmback, and Canon's start-up.
 *
 * Canon's own start-up code, with its start-up switch on, loads
 * AUTOEXEC.BIN from the card to 0x800000 and jumps to it. This moves
 * Filmback's small resident part to the top of Canon's memory pool, starts
 * Canon's firmware the way Canon does, but with that pool 512 KB smaller,
 * and adds one task of its own. From then on Canon is in charge.
 *
 * start_canon is Canon's routine at FF810054 step for step. It was worked
 * out by Trammell Hudson, Coutts and others for Magic Lantern, whose 2012
 * build for this camera has been started many thousands of times; tests/
 * boot.py checks that this one makes the same calls and register writes,
 * with the same values, in the same order. Nothing in here should ever
 * need to change.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
        .syntax unified
        .cpu    arm946e-s
        .arm

        .macro  ROM addr
        .set    rom_\@, \addr
        .type   rom_\@, %function
        bl      rom_\@
        .endm

        .section .head, "ax"
        .global _start
_start: b       1f
        .ascii  "gaonisoy"              /* Canon's start-up looks for this */
1:      mrs     r0, cpsr
        bic     r0, r0, #0x3F
        orr     r0, r0, #0xD3
        msr     cpsr_fc, r0
        mov     sp, #0x1900
        mov     fp, #0

        /* The resident part goes to where it will live. Everything is found
         * from where this runs, as in Magic Lantern's build: whether that is
         * 0x00800000 or the same memory past the cache makes no difference. */
        adr     r0, _start
        ldr     r1, =_resident_offset
        add     r0, r0, r1
        ldr     r1, =_resident
        ldr     r2, =_resident_end
2:      ldmia   r0!, {r3-r10}
        stmia   r1!, {r3-r10}
        cmp     r1, r2
        blo     2b

        /* out of the cache and into memory, by place and by address */
        mov     r3, #4
        mov     r1, #0
3:      mov     r2, #0
4:      orr     ip, r2, r1
        mcr     p15, 0, ip, c7, c14, 2
        add     r2, r2, #0x20
        cmp     r2, #0x400
        bne     4b
        subs    r3, r3, #1
        add     r1, r1, #0x40000000
        bne     3b
        ldr     r1, =_resident
        ldr     r2, =_resident_end
5:      mcr     p15, 0, r1, c7, c14, 1
        add     r1, r1, #0x20
        cmp     r1, r2
        blo     5b
        mov     r3, #0
        mcr     p15, 0, r3, c7, c5, 0   @ forget old instructions
        mcr     p15, 0, r3, c7, c6, 0   @ and old data
        mcr     p15, 0, r3, c7, c10, 4  @ wait for memory to catch up
        ldr     pc, =resident
        .ltorg

        .section .text.start, "ax"
        .global resident
resident:
        ldr     r3, =_bss
        ldr     r1, =_bss_end
        mov     r2, #0
1:      cmp     r3, r1
        strlo   r2, [r3], #4
        blo     1b
        mov     r0, #2

/* ---- from here on: FF810054 ---- */
start_canon:
        teq     r0, #2
        mov     r1, #0x78
        mcr     p15, 0, r1, c1, c0, 0
        mov     r1, #0
        mcr     p15, 0, r1, c7, c10, 4
        mcr     p15, 0, r1, c7, c7, 0
        ldr     r0, =0x40000006
        mcr     p15, 0, r0, c9, c1, 0
        mrc     p15, 0, r0, c1, c0, 0
        orr     r0, r0, #0x10000
        mcr     p15, 0, r0, c1, c0, 0
        mrs     r1, cpsr
        bic     r1, r1, #0x3F
        orr     r1, r1, #0xD3
        msr     cpsr_fc, r1
        ldr     r2, =0xC0200000         @ no interrupts yet
        mvn     r1, #0
        str     r1, [r2, #0x10C]
        str     r1, [r2, #0x0C]
        str     r1, [r2, #0x1C]
        str     r1, [r2, #0x2C]
        str     r1, [r2, #0x3C]
        str     r1, [r2, #0x4C]
        str     r1, [r2, #0x5C]
        str     r1, [r2, #0x6C]
        str     r1, [r2, #0x7C]
        str     r1, [r2, #0x8C]
        str     r1, [r2, #0x9C]
        str     r1, [r2, #0xAC]
        str     r1, [r2, #0xBC]
        str     r1, [r2, #0xCC]
        str     r1, [r2, #0xDC]
        str     r1, [r2, #0xEC]
        str     r1, [r2, #0xFC]
        ldr     r1, =0xC0220000
        mov     r2, #0x46
        str     r2, [r1, #0x94]
        mov     r1, #0xC0000000
        ldr     r2, =0xD9C50000
        str     r2, [r1, #0x10]
        ldr     sp, =0x40000FFC
        mov     fp, #0
        ldr     pc, =1f

1:      mov     r4, r0
        ldr     r3, =0xC0220094
        mov     r2, #0x44
        str     r2, [r3]

        /* So far this was only setting up the processor, as Canon's start-up
         * does it on any version. From here on it relies on addresses in
         * firmware 1.1.1. With any other, start Canon's from the top and leave
         * it alone. Not looked at earlier, because this is where Canon first
         * reads the upper part of its ROM. */
        bl      rom_is_111
        cmp     r0, #0
        ldreq   pc, =0xFF810000

        ldr     r3, =0x0002EF50         @ Canon's variables, from the ROM
        sub     r2, r3, #0x1900
        mov     r3, r2, lsr #2
        ldr     r0, =0xFFB5CAD0
        mov     r1, #0x1900
        mov     r2, r3
        ROM     0xFF810318
        ldr     r3, =0xC0220094
        mov     r2, #0x46
        str     r2, [r3]
        mov     r0, r4

        ROM     0xFF810E84
        mov     r0, #1
        mov     r1, #2
        ROM     0xFFB45FCC              @ cacheLibInit
        ROM     0xFFB35004
        ROM     0xFF810764
        ROM     0xFF810A64

        sub     sp, sp, #8
        ROM     0xFFB464CC
        ROM     0xFFB56278
        ldr     r3, =0x00011BAC
        ldr     r0, =0x0002DC0C
        ldr     r1, [r3]
        ldr     r2, =0x0002E420
        mov     r3, #0x100
        ROM     0xFFB51D30
        ldr     r3, =0x00011B6C
        ldr     r0, =0x00011F0C
        ldr     r1, [r3]
        ROM     0xFFB51D30
        ldr     r3, =0x00011C28
        ldr     r0, =0x0002B948
        ldr     r1, [r3]
        ROM     0xFFB51D30
        ROM     0xFFB5ADF8
        ROM     0xFF8108C0
        mov     r3, r0
        mov     r2, #0xC00
        str     r2, [sp]
        mov     r2, #0
        str     r2, [sp, #4]
        ldr     r0, =root
        mov     r1, #0x4000
        ldr     r2, =0x0002EF50
        ROM     0xFFB534B8              @ kernelInit: does not come back
2:      b       2b
        .ltorg

/* Canon's first task. */
root:   stmfd   sp!, {r4, r5, r6, r7, r11, lr}
        mov     r6, r0
        mov     r7, r1
        ROM     0xFF810F14
        mov     r0, r6
        mov     r1, r7
        ROM     0xFFB4B664
        mov     r0, r6
        mov     r1, r7
        ROM     0xFFB4C0DC
        ROM     0xFF810B60              @ MMU_Config
        ROM     0xFF810A38
        ROM     0xFF810F58
        ROM     0xFF810F3C
        ROM     0xFF810F84
        ROM     0xFFB33DFC

        sub     sp, sp, #44
        ldr     r3, =0x386D4380
        ldr     r5, =0xC0220094
        ldr     r0, =0xFF811000
        str     r3, [sp, #4]
        ROM     0xFFB48728
        ROM     0xFFB2B114
        ROM     0xFFB10D68
        mov     r0, r5
        ROM     0xFFB291AC
        ldr     r1, =_resident          @ the one change: Canon says 0xA00000
        mov     r0, #0x280000
        ROM     0xFFB2F5CC              @ the memory pool: from, to
        ROM     0xFFB18668
        ldr     r0, [sp, #4]
        ROM     0xFFB2D814
        ROM     0xFFB189A4
        ROM     0xFFB1FA38
        ROM     0xFFB12828
        mov     r0, #0xF8000000
        ROM     0xFFB2A3E0
        ROM     0xFFB14C44
        mov     r0, #50
        ROM     0xFFB1FDAC
        ldr     r2, =0x1B40
        mov     r1, #8
        mov     r0, #16
        ROM     0xFFB136CC
        ROM     0xFFB1DC44
        mov     r0, #0
        ROM     0xFFB1C004
        ROM     0xFFB14F6C
        mov     r0, #3
        ROM     0xFFB29918
        ROM     0xFFB2979C
        add     r4, sp, #8
        add     r0, sp, #4
        mov     r1, r4
        ROM     0xFFB2DA7C
        mov     r0, r4
        ROM     0xFFB110BC
        ROM     0xFFB2CB40
        mov     r0, #1
        ROM     0xFFB2DBFC
        ROM     0xFFB2DC58
        mov     r0, r5
        ROM     0xFFB291E8
        mov     r2, #0x180000
        mov     r3, #0x80000
        mov     r1, #0x1F
        mov     r0, #2
        ROM     0xFFB20534
        mov     r1, #7
        mvn     r0, #0
        ROM     0xFFB20A5C
        mov     r0, r5
        ROM     0xFFB291AC
        ldr     r0, =0xFF812018
        mov     r1, #0
        ROM     0xFFB2DAF4
        ldr     r3, =0xFF810FF4
        ldr     r4, [r3]
        mov     r1, #10
        mov     r0, r4
        ROM     0xFFB16D84
        ldr     r3, =0x00001B70
        ands    r5, r0, #1
        str     r0, [r3]
        beq     1f
        mov     r3, r0
        mov     r1, #6
        mov     r0, #0
        ldr     r2, =0xFF81100C
        ROM     0xFFB20698
        b       9f
1:      ldr     r3, =0xFF81138C         @ Canon's own start-up task
        mov     r0, r4
        mov     r1, #0x17
        mov     r2, #0x1800
        str     r5, [sp]
        ROM     0xFFB18B40
        bl      add_our_task
        mov     r3, r0
        ands    r0, r3, #1
        beq     2f
        mov     r0, r5
        mov     r1, #6
        ldr     r2, =0xFF811038
        ROM     0xFFB20698
        b       9f
2:      mov     r1, #6
        ldr     r2, =0xFF811060
        ldr     r3, =0x00001B68
        ROM     0xFFB20698
        ROM     0xFF8B7DB0
        ROM     0xFFB207B8
        ROM     0xFFB2AD78
        ldr     r0, =0xFF811078
        ROM     0xFFB22394
9:      add     sp, sp, #44
        ldmfd   sp!, {r4, r5, r6, r7, r11, pc}
        .ltorg

/* ---- and one of ours, below everything of Canon's ---- */
add_our_task:
        stmfd   sp!, {r3, lr}
        mov     r3, #0
        str     r3, [sp]
        mov     r1, #0x1F
        mov     r2, #0x2000
        ldr     r3, =begin
        ldr     r0, =name
        ROM     0xFFB18B40
        ldmfd   sp!, {r3, pc}
        .ltorg
name:   .asciz  "FilmbackStart"
        .balign 4

/* Canon's system may start a task with its stack at an odd word. The
 * compiler counts on an even one. */
begin:  stmfd   sp!, {r4, lr}
        mov     r4, sp
        bic     sp, sp, #7
        bl      starter
        mov     sp, r4
        ldmfd   sp!, {r4, pc}
