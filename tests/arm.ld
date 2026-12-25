/* The test program sits where the real one does on the camera. */
SECTIONS
{
    . = 0x00980000;
    .text : { KEEP(*(.table)) *arm_main.o(.rodata.arm_table) *(.text.fb_render) *(.text.fb_print) *(.text .text.* .rodata .rodata.*) }
    .data : { *(.data .data.*) }
    .bss  : { *(.bss .bss.* COMMON) }
    _end = .;
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
