/* FILMBACK.BIN: the main program, loaded by the starter. */
OUTPUT_ARCH(arm)
ENTRY(app_start)
SECTIONS
{
    .image 0x00984000 :
    {
        KEEP(*(.header))
        *(.text.fb_render) *(.text.fb_print)    /* see engine/fb_int.h */
        *(.text .text.*) *(.rodata .rodata.*)
        . = ALIGN(32);
        _fixed_end = .;                 /* nothing up to here ever changes */
        *(.data .data.*)
        . = ALIGN(4);
        _image_end = .;
    }
    .bss (NOLOAD) : ALIGN(32) { _app_bss = .; *(.bss .bss.* COMMON) . = ALIGN(32); _app_bss_end = .; }
    ASSERT(_app_bss_end <= 0x00A00000, "Filmback has outgrown its memory")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
