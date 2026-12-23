/* AUTOEXEC.BIN: a head that runs where Canon loads it, and the resident
 * part that it moves to 0x980000. */
OUTPUT_ARCH(arm)
ENTRY(_start)
SECTIONS
{
    .head 0x00800000 : { *(.head) *(.head.code) *(.head.data) . = ALIGN(32); }
    .resident 0x00980000 : AT(LOADADDR(.head) + SIZEOF(.head))
    {
        _resident = .;
        KEEP(*(.interface))
        *(.text.start) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*)
        . = ALIGN(32);
        _resident_end = .;
    }
    _resident_load = LOADADDR(.resident);
    .bss (NOLOAD) : { _bss = .; *(.bss .bss.* COMMON) . = ALIGN(4); _bss_end = .; }
    ASSERT(_bss_end <= 0x00984000, "the starter has outgrown its 16 KB")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
