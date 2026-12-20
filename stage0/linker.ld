/* Flat, position-independent image. Linked at 0; real load address is
 * whatever s-boot chooses. Layout: [Image header][chain desc][code][data][stack] */
ENTRY(_start)
SECTIONS
{
    . = 0;
    _start = .;
    .text.boot : { *(.text.boot) }
    .chain     : { KEEP(*(.chain)) }
    .text      : { *(.text .text.*) }
    .rodata    : { *(.rodata .rodata.*) }
    .data      : { *(.data .data.*) }
    .stack     : { *(.stack) }
    _end = .;
    __image_size = _end - _start;
    /DISCARD/  : { *(.comment) *(.note*) *(.eh_frame*) *(.bss*) }
}
