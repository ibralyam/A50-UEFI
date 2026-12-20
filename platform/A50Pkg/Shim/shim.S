/* A50 UEFI shim: first thing stage0 runs after copying the payload to CHAIN_LOAD_ADDR.
 *
 *   payload = [ shim (4 KiB: this code + a tiny DTB) ][ A50_EFI.fd ]
 *
 * s-boot's own DTB (x0) is NOT given to EDK2: ArmVirt's PrePi copies the DTB into the 32 KiB in front of the FV
 * and trusts /memory from it. We hand it the minimal tree built by tools/mkfdt.py instead.
 * The FD starts with an arm64 "Image" header (code0: adr x1,.) so it can sit at any address.
 */
    .section .text, "ax"
    .global _start
_start:
    mov     x19, x0                 /* original (s-boot) DTB; kept for later stages in x19 only */
    adr     x0, shim_dtb
    b       fd_entry
    .balign 16
    .org    0x100
shim_dtb:
    .incbin SHIM_DTB
    .org    0x1000
fd_entry:                           /* the FD is appended here by tools/mkpayload.py */
