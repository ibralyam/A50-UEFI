#ifndef IMAGE_FLAGS
#define IMAGE_FLAGS 0xa
#endif
#ifndef IMAGE_TEXT_OFFSET
#define IMAGE_TEXT_OFFSET 0x80000
#endif
/* stage0 entry: Linux arm64 Image header + exception vectors.
 *
 * Android boot images on Samsung phones carry a "kernel"; the bootloader
 * (s-boot) loads it and jumps to its first instruction with the arm64 boot
 * protocol register state (x0 = DTB physical address). We present a valid
 * arm64 Image header so any header sanity check passes, then run position-
 * independent code (everything is PC-relative, see `make pic-check`).
 */
    .section .text.boot, "ax"
    .global _start
_start:
    b       _entry                  /* code0: branch over the header       */
    .word   0                       /* code1                               */
    .quad   IMAGE_TEXT_OFFSET       /* text_offset                         */
    .quad   __image_size            /* image_size                          */
    .quad   IMAGE_FLAGS             /* flags: 0xa = LE, 4K, place ANYWHERE; 0x2 = fixed text_offset */
    .quad   0, 0, 0                 /* res2..res4                          */
    .word   0x644d5241              /* magic "ARM\x64"                     */
    .word   0                       /* res5                                */

    .section .text, "ax"
_entry:
    msr     daifset, #0xf           /* mask D,A,I,F                        */
    mov     x19, x0                 /* keep bootloader-provided registers  */
    mov     x20, x1
    mov     x21, x2
    mov     x22, x3
    adr     x23, _start             /* actual load address                 */

    msr     spsel, #1                /* use SP_ELx so exceptions share stack */
    adr     x9, _stack_top
    mov     sp, x9

    adr     x9, vectors
    mrs     x10, CurrentEL
    lsr     x10, x10, #2
    cmp     x10, #2
    b.eq    2f
    cmp     x10, #3
    b.eq    3f
    msr     vbar_el1, x9
    b       4f
2:  msr     vbar_el2, x9
    b       4f
3:  msr     vbar_el3, x9
4:  isb

    mov     x0, x19
    mov     x1, x20
    mov     x2, x21
    mov     x3, x22
    mov     x4, x23
    bl      stage0_main
5:  wfi
    b       5b

/* ---- exception vectors: every entry funnels into exception_main(idx) ---- */
    .macro  ventry idx
    .balign 128
    mov     x0, #\idx
    b       exc_common
    .endm

    .balign 2048
vectors:
    .irp    i, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    ventry  \i
    .endr

exc_common:
    bl      exception_main
6:  wfi
    b       6b

    /* Stack lives in the image (PROGBITS) so no RAM address is assumed. */
    .section .stack, "aw", @progbits
    .balign 16
    .space  16384
    .global _stack_top
_stack_top:
