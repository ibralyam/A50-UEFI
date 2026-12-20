/* Tiny test payload for stage0's chain loader. Linked at the absolute address stage0 copies it to
 * (CHAIN_LOAD_ADDR, default 0x90000000).  Entered at its first byte with x0 = DTB. EL1, MMU/caches off. */
    .section .text.boot, "ax"
    .global _start
_start:
    msr     daifset, #0xf
    mov     x19, x0
    adr     x9, _stack_top
    mov     sp, x9
    mov     x0, x19
    adr     x1, _start
    bl      payload_main
1:  wfi
    b       1b
    .section .stack, "aw", %nobits
    .balign 16
    .skip   0x4000
_stack_top:
