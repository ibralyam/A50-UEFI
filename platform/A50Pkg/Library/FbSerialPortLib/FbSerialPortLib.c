/** @file
  "Serial port" that draws on the framebuffer. The phone has no reachable UART, so DEBUG() text goes to the screen.

  The text cursor must survive across modules (PrePi, DXE core, every driver link their own copy of this library
  and have separate statics), so it lives in TPIDR_EL0, which nothing in this firmware uses. A magic in the upper
  half marks it as valid; the first call (PrePi) finds no magic, clears the screen and starts at the top.
**/
#include <Base.h>
#include <Library/SerialPortLib.h>
#include <Library/PcdLib.h>
#include "fbcon.h"

#define CUR_MAGIC  0xA50C0000ULL

STATIC BOOLEAN
HasPrefix (
  IN UINT8        *Buf,
  IN UINTN        Len,
  IN CONST CHAR8  *Pfx
  )
{
  UINTN  I;

  for (I = 0; Pfx[I] != 0; I++) {
    if ((I >= Len) || (Buf[I] != (UINT8)Pfx[I])) {
      return FALSE;
    }
  }

  return TRUE;
}

STATIC UINT64
ReadCur (
  VOID
  )
{
  UINT64  V;

  __asm__ volatile ("mrs %0, tpidr_el0" : "=r" (V));
  return V;
}

STATIC VOID
WriteCur (
  UINT64  V
  )
{
  __asm__ volatile ("msr tpidr_el0, %0" :: "r" (V));
}

STATIC VOID
OpenConsole (
  struct fbcon  *C,
  BOOLEAN       Reset
  )
{
  struct fb  F;
  UINT64     Cur;

  F.base      = (volatile u32 *)(UINTN)PcdGet64 (PcdFbBase);
  F.width     = PcdGet32 (PcdFbWidth);
  F.height    = PcdGet32 (PcdFbHeight);
  F.stride_px = PcdGet32 (PcdFbStrideBytes) / 4;
  F.bgr       = PcdGet32 (PcdFbBgr) != 0;
  fbcon_init (C, &F, 8, 8, PcdGet32 (PcdDebugConsoleScale), 0xE0E0E0, 0x000020);

  Cur = ReadCur ();
  if (Reset || ((Cur >> 32) != (CUR_MAGIC >> 16))) {
    fb_fill (&F, 0x000020);
    C->cx = 0;
    C->cy = 0;
    WriteCur (((CUR_MAGIC >> 16) << 32) | 0);
  } else {
    C->cx = (u32)(Cur & 0xFFFF);
    C->cy = (u32)((Cur >> 16) & 0xFFFF);
    if (C->cx >= C->cols) {
      C->cx = 0;
    }

    if (C->cy >= C->rows) {
      C->cy = 0;
    }
  }
}

RETURN_STATUS
EFIAPI
SerialPortInitialize (
  VOID
  )
{
  struct fbcon  C;

  OpenConsole (&C, FALSE);        // idempotent: only the very first call clears the screen
  return RETURN_SUCCESS;
}

UINTN
EFIAPI
SerialPortWrite (
  IN UINT8  *Buffer,
  IN UINTN  NumberOfBytes
  )
{
  struct fbcon  C;
  UINTN         I;

  //
  // Drop pure noise so the whole boot log fits on one screen: debugger hints with long host paths, protocol
  // install traces, image-protection traces and the HOB memory-allocation dump.
  //
  if (HasPrefix (Buffer, NumberOfBytes, "add-symbol-file") ||
      HasPrefix (Buffer, NumberOfBytes, "InstallProtocolInterface") ||
      HasPrefix (Buffer, NumberOfBytes, "ProtectUefiImageCommon") ||
      HasPrefix (Buffer, NumberOfBytes, "Memory Allocation") ||
      HasPrefix (Buffer, NumberOfBytes, "  - 0x") ||
      HasPrefix (Buffer, NumberOfBytes, " - 0x"))
  {
    return NumberOfBytes;
  }

  OpenConsole (&C, FALSE);

  for (I = 0; I < NumberOfBytes; I++) {
    fbcon_putc (&C, (char)Buffer[I]);
  }

  //
  // MMU / exception state, printed after a few well-known lines (SCTLR bit0 = M, bit2 = C, bit12 = I).
  //
  if (HasPrefix (Buffer, NumberOfBytes, "UEFI firmware (version") ||
      HasPrefix (Buffer, NumberOfBytes, "ReplaceTableEntry") ||
      HasPrefix (Buffer, NumberOfBytes, "EMU Variable FVB"))
  {
    UINT64  Sctlr, Tcr, Ttbr, Esr, Far, Elr, El;
    __asm__ volatile ("mrs %0, sctlr_el1" : "=r" (Sctlr));
    __asm__ volatile ("mrs %0, tcr_el1" : "=r" (Tcr));
    __asm__ volatile ("mrs %0, ttbr0_el1" : "=r" (Ttbr));
    __asm__ volatile ("mrs %0, esr_el1" : "=r" (Esr));
    __asm__ volatile ("mrs %0, far_el1" : "=r" (Far));
    __asm__ volatile ("mrs %0, elr_el1" : "=r" (Elr));
    __asm__ volatile ("mrs %0, CurrentEL" : "=r" (El));
    fbcon_puts (&C, "A50: EL=");   fbcon_hex (&C, El >> 2, 1);
    fbcon_puts (&C, " SCTLR=");    fbcon_hex (&C, Sctlr, 8);
    fbcon_puts (&C, " TCR=");      fbcon_hex (&C, Tcr, 8);
    fbcon_puts (&C, " TTBR0=");    fbcon_hex (&C, Ttbr, 16);
    fbcon_puts (&C, "\nA50: ESR=");  fbcon_hex (&C, Esr, 8);
    fbcon_puts (&C, " FAR=");      fbcon_hex (&C, Far, 16);
    fbcon_puts (&C, " ELR=");      fbcon_hex (&C, Elr, 16);
    fbcon_puts (&C, "\n");
  }


  WriteCur (((CUR_MAGIC >> 16) << 32) | ((UINT64)C.cy << 16) | C.cx);
  return NumberOfBytes;
}

UINTN
EFIAPI
SerialPortRead (
  OUT UINT8  *Buffer,
  IN  UINTN  NumberOfBytes
  )
{
  return 0;
}

BOOLEAN
EFIAPI
SerialPortPoll (
  VOID
  )
{
  return FALSE;
}

RETURN_STATUS
EFIAPI
SerialPortSetControl (
  IN UINT32  Control
  )
{
  return RETURN_UNSUPPORTED;
}

RETURN_STATUS
EFIAPI
SerialPortGetControl (
  OUT UINT32  *Control
  )
{
  *Control = 0;
  return RETURN_SUCCESS;
}

RETURN_STATUS
EFIAPI
SerialPortSetAttributes (
  IN OUT UINT64              *BaudRate,
  IN OUT UINT32              *ReceiveFifoDepth,
  IN OUT UINT32              *Timeout,
  IN OUT EFI_PARITY_TYPE     *Parity,
  IN OUT UINT8               *DataBits,
  IN OUT EFI_STOP_BITS_TYPE  *StopBits
  )
{
  return RETURN_UNSUPPORTED;
}
