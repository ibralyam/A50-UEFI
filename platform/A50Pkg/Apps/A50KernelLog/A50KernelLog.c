/** @file
  Shows the text the Samsung kernel left in the debug-snapshot "log_kernel" reserved RAM (0xF9010000, 2 MiB, from the DTB
  /reserved-memory/debug_snapshot/log_kernel). That RAM survives a warm reset, so after a failed Linux boot attempt this app can show how far
  the kernel got. Lines that could carry identifiers (serial, IMEI, MAC, command line) are replaced by "[redacted]". Vol+/Vol- page, Power exits.
  UNVERIFIED: whether s-boot clears this region on the next boot and what its exact layout is (this just extracts printable text lines).
**/
#include <Uefi.h>
#include <Pi/PiDxeCis.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/DebugLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>

#define LOG_BASE   0xF9010000ULL
#define LOG_SIZE   0x200000ULL
#define MAX_LINES  6000
#define LINE_W     140
#define PAGE_ROWS  24

STATIC
BOOLEAN
Sensitive (
  IN CONST CHAR8  *L
  )
{
  STATIC CONST CHAR8 *Bad[] = { "serial", "SERIAL", "imei", "IMEI", "mac", "MAC", "bdaddr", "androidboot", "Command line", "cmdline", "Serial" };
  UINTN  I, N, M;

  for (I = 0; I < ARRAY_SIZE (Bad); I++) {
    N = AsciiStrLen (Bad[I]);
    M = AsciiStrLen (L);
    for (UINTN J = 0; J + N <= M; J++) {
      if (CompareMem (L + J, Bad[I], N) == 0) {
        return TRUE;
      }
    }
  }

  return FALSE;
}

EFI_STATUS
EFIAPI
A50KernelLogMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS       Status;
  volatile UINT8   *P;
  UINT64           I, Nonzero = 0, Printable = 0;
  CHAR8            (*Lines)[LINE_W];
  UINTN            Count = 0, Col = 0, Top, R;
  UINTN            Idx;
  EFI_INPUT_KEY    Key;
  CHAR8            Cur[LINE_W];

  Status = gDS->AddMemorySpace (EfiGcdMemoryTypeSystemMemory, LOG_BASE, LOG_SIZE, EFI_MEMORY_WC);
  Print (L"AddMemorySpace = %r\n", Status);
  Status = gDS->SetMemorySpaceAttributes (LOG_BASE, LOG_SIZE, EFI_MEMORY_WC);
  Print (L"SetMemorySpaceAttributes = %r\n", Status);

  P = (volatile UINT8 *)(UINTN)LOG_BASE;
  for (I = 0; I < LOG_SIZE; I += 8) {
    if (*(volatile UINT64 *)(UINTN)(LOG_BASE + I) != 0) {
      Nonzero += 8;
    }
  }

  Lines = AllocateZeroPool ((UINTN)MAX_LINES * LINE_W);
  if (Lines == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (I = 0; I < LOG_SIZE && Count < MAX_LINES; I++) {
    UINT8  C = P[I];
    if (C == '\n' || C == 0 || Col >= LINE_W - 1) {
      if (Col >= 12) {
        Cur[Col] = 0;
        if (Sensitive (Cur)) {
          AsciiStrCpyS (Lines[Count++], LINE_W, "[redacted]");
        } else {
          AsciiStrCpyS (Lines[Count++], LINE_W, Cur);
        }

        Printable += Col;
      }

      Col = 0;
      continue;
    }

    if (C >= 0x20 && C < 0x7F) {
      Cur[Col++] = (CHAR8)C;
    } else {
      Col = 0;                         // binary garbage: restart the line
    }
  }

  {
    // Keep only the interesting lines (own init, rootfs/init failures, panics, SysMMU faults) so one photo is enough.
    STATIC CONST CHAR8 *Keep[] = { "a50init", "/init", "panic", "page fault", "unable to mount", "vfs:", "oops", "failed to execute", "no working init", "freeing unused", "initramfs", "unpacking" };
    UINTN Out = 0;
    for (UINTN L = 0; L < Count; L++) {
      BOOLEAN Hit = FALSE;
      UINTN   M   = AsciiStrLen (Lines[L]);
      for (UINTN K = 0; K < ARRAY_SIZE (Keep) && !Hit; K++) {
        UINTN N = AsciiStrLen (Keep[K]);
        for (UINTN J = 0; J + N <= M && !Hit; J++) {
          UINTN X = 0;
          while (X < N && (Lines[L][J + X] | 0x20) == Keep[K][X]) {
            X++;
          }
          Hit = (X == N);
        }
      }
      if (Hit) {
        if (Out != L) {
          AsciiStrCpyS (Lines[Out], LINE_W, Lines[L]);
        }
        Out++;
      }
    }
    if (Out > 0) {
      Count = Out;
    }
  }
  Print (L"log_kernel @0x%lx: %lu non-zero bytes, %u text lines, %lu text bytes\n", LOG_BASE, Nonzero, (UINT32)Count, Printable);
  Print (L"Vol+/Vol- page, Power exits. Starting in 4 s...\n");
  gBS->Stall (4000000);

  Top = (Count > PAGE_ROWS) ? Count - PAGE_ROWS : 0;       // default: tail
  {
    // Jump to the first oops-looking line so the user does not have to page through thousands of lines.
    STATIC CONST CHAR8 *Key2[] = { "Unable to handle", "Internal error", "Kernel panic", "Oops" };
    for (UINTN L = 0; L < Count; L++) {
      for (UINTN K = 0; K < ARRAY_SIZE (Key2); K++) {
        UINTN N = AsciiStrLen (Key2[K]), M = AsciiStrLen (Lines[L]);
        for (UINTN J = 0; J + N <= M; J++) {
          if (CompareMem (Lines[L] + J, Key2[K], N) == 0) {
            Top = (L > 3) ? L - 3 : 0;      // keep scanning: the LAST match is the real fault
            break;
          }
        }
      }
    }
  }
  for ( ; ;) {
    gST->ConOut->ClearScreen (gST->ConOut);
    Print (L"lines %u..%u of %u (oops first if found)\n", (UINT32)Top, (UINT32)MIN (Top + PAGE_ROWS, Count), (UINT32)Count);
    for (R = 0; R < PAGE_ROWS && Top + R < Count; R++) {
      CHAR16  W[LINE_W];
      for (Idx = 0; Idx < LINE_W - 1 && Lines[Top + R][Idx] != 0; Idx++) {
        W[Idx] = Lines[Top + R][Idx];
      }

      W[Idx] = 0;
      Print (L"%s\n", W);
    }

    gBS->WaitForEvent (1, &gST->ConIn->WaitForKey, &Idx);
    gST->ConIn->ReadKeyStroke (gST->ConIn, &Key);
    if (Key.UnicodeChar == L'\r') {
      break;
    }

    if (Key.ScanCode == SCAN_ESC) {
      break;
    }

    if (Key.ScanCode == SCAN_UP) {
      Top = (Top > PAGE_ROWS) ? Top - PAGE_ROWS : 0;
    } else if (Key.ScanCode == SCAN_DOWN) {
      Top = MIN (Top + PAGE_ROWS, (Count > PAGE_ROWS) ? Count - PAGE_ROWS : 0);
    }
  }

  FreePool (Lines);
  return EFI_SUCCESS;
}
