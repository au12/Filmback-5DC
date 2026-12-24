/* AUTOEXEC.BIN. Everything that starts the camera is where it is in Magic
 * Lantern's 2012 build, in the file and in memory; see start.S. Filmback's own
 * part is in between, in the 16 KB from 0x980000. */
OUTPUT_ARCH(arm)
ENTRY(_start)
SECTIONS
{
    .head  0x00800000 : { KEEP(*(.ml_head)) }
    .start 0x00980000 : AT(0x00801000) { KEEP(*(.ml_start)) }
    .task  0x00980750 : AT(0x00801750) { KEEP(*(.ml_task)) }
    .resident 0x00980780 : AT(0x00801780)
    {
        KEEP(*(.interface))
        *(.text.start) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*)
        . = ALIGN(32);
    }
    .bss (NOLOAD) : { _bss = .; *(.bss .bss.* COMMON) . = ALIGN(4); _bss_end = .; }
    .move 0x00835000 : AT(0x00835000) { KEEP(*(.ml_move)) }
    ASSERT(_bss_end <= 0x00984000, "the starter has outgrown its 16 KB")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
