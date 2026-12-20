ENTRY(_start)
SECTIONS
{
    . = LOAD_ADDR;
    .text.boot : { *(.text.boot) }
    .text      : { *(.text .text.*) }
    .rodata    : { *(.rodata .rodata.*) }
    .data      : { *(.data .data.*) }
    .stack (NOLOAD) : { *(.stack) }
    /DISCARD/  : { *(.comment) *(.note*) *(.eh_frame*) *(.bss*) }
}
