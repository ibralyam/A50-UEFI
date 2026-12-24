/** @file
  Boots the Linux kernel that was packed into the boot.img next to stage0 and EDK2.

  The boot.img "kernel" field is [ stage0 | shim+EDK2 FD | "A50LINUX" header page | arm64 Image ]. s-boot loads the whole field to RAM
  (stage0 ran at 0x80148000, VERIFIED), stage0 copies only the FD to 0x90000000. The Image therefore still sits in RAM below the memory UEFI
  uses. s-boot also placed the boot.img ramdisk at 0x89000000 and its DTB at 0x8a000000 and wrote /chosen linux,initrd-* and the command
  line into that DTB (both read from a live TWRP DTB: initrd-start 0x89000000). We hand exactly those to Linux, like s-boot does:
  x0 = DTB, x1..x3 = 0, MMU off, D-cache clean, EL1 (stage0 and EDK2 run at EL1, VERIFIED).

  UNVERIFIED on device until the first run: whether this kernel survives UEFI having touched GIC/timer (we switch them off below).
**/
#ifndef A50_NO_CLEAR_WINEN
#define A50_CLEAR_WINEN 1   // v75 default on; build with -DA50_NO_CLEAR_WINEN to get the v74-and-earlier behaviour
#endif
#include <Uefi.h>
#include <Pi/PiDxeCis.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/DebugLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/IoLib.h>
#include <Library/ArmLib.h>
#include <Library/CacheMaintenanceLib.h>

#define SCAN_BASE   0x80000000ULL
#define SCAN_LIMIT    0x8A000000ULL
#define KERNEL_DEST 0x80080000ULL      // 2 MiB aligned base + text_offset 0x80000 (Image header: text_offset 0x80000, flags 0xa = any base)
#define DTB_ADDR    0x8A000000ULL
#define INITRD_ADDR 0x89000000ULL
#define GICD_BASE   0x12301000UL
#define GICC_BASE   0x12302000UL

typedef VOID (*LINUX_ENTRY)(UINT64 Dtb, UINT64 X1, UINT64 X2, UINT64 X3);

STATIC
VOID
Fail (
  IN CONST CHAR16  *Msg
  )
{
  Print (L"\nA50 Linux boot: %s\nReturning to the menu in 8 s.\n", Msg);
  gBS->Stall (8000000);
}

//
// Clean + invalidate the whole data cache by set/way (CacheMaintenanceLib's WriteBackInvalidateDataCache ASSERTs on ARM). Needed because
// UEFI's own code and the copied kernel may still be dirty in cache while the MMU and caches are about to be switched off.
//
STATIC
VOID
CleanInvalidateAll (
  VOID
  )
{
  UINT64  Clidr, Level, Ccsidr, LineShift, Ways, Sets, WayShift, Way, Set, Val;

  __asm__ volatile ("dsb sy\n mrs %0, clidr_el1" : "=r"(Clidr) :: "memory");
  for (Level = 0; Level < 7; Level++) {
    UINT64  Type = (Clidr >> (Level * 3)) & 7;
    if (Type < 2) {
      continue;                                   // no data/unified cache at this level
    }

    __asm__ volatile ("msr csselr_el1, %0\n isb" :: "r"(Level << 1) : "memory");
    __asm__ volatile ("mrs %0, ccsidr_el1" : "=r"(Ccsidr));
    LineShift = (Ccsidr & 7) + 4;
    Ways      = (Ccsidr >> 3) & 0x3FF;
    Sets      = (Ccsidr >> 13) & 0x7FFF;
    WayShift  = (Ways == 0) ? 0 : (UINT64)__builtin_clz ((UINT32)Ways);   // 32-bit way field, as DC CISW expects
    for (Way = 0; Way <= Ways; Way++) {
      for (Set = 0; Set <= Sets; Set++) {
        Val = (Way << WayShift) | (Set << LineShift) | (Level << 1);
        __asm__ volatile ("dc cisw, %0" :: "r"(Val) : "memory");
      }
    }
  }

  __asm__ volatile ("dsb sy\n isb" ::: "memory");
}

//
// Progress markers drawn straight into the scan-out buffer (physical portrait coordinates, 1080 px wide, stride 4320 B), valid after
// ExitBootServices and with the MMU off. Band N is 40 rows high at y = N * 60. Seen from the sideways-held phone they are stripes at the edge.
//
STATIC
VOID
Mark (
  IN UINT32  Band,
  IN UINT32  Color
  )
{
  volatile UINT32  *Fb = (volatile UINT32 *)(UINTN)0xCA000000ULL;
  UINT32           X, Y;

  for (Y = Band * 60; Y < Band * 60 + 40; Y++) {
    for (X = 0; X < 1080; X++) {
      Fb[Y * 1080 + X] = Color;
    }
  }
}


//
// Minimal FDT walk: print /chosen linux,initrd-start/end and the kernel command line tokens, minus anything that may identify the device
// (androidboot.*, serial/imei/mac/bdaddr style tokens are only counted).
//
STATIC UINT32 Be32 (CONST UINT8 *P) { return ((UINT32)P[0] << 24) | ((UINT32)P[1] << 16) | ((UINT32)P[2] << 8) | P[3]; }

STATIC
BOOLEAN
HasSub (
  IN CONST CHAR8  *Hay,
  IN CONST CHAR8  *Needle
  )
{
  UINTN  N = AsciiStrLen (Needle), M = AsciiStrLen (Hay);
  for (UINTN J = 0; J + N <= M; J++) {
    if (AsciiStrnCmp (Hay + J, Needle, N) == 0) {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
VOID
ShowChosen (
  IN UINT64  Dtb
  )
{
  CONST UINT8  *B     = (CONST UINT8 *)(UINTN)Dtb;
  CONST UINT8  *St    = B + Be32 (B + 8);
  CONST CHAR8  *Str   = (CONST CHAR8 *)(B + Be32 (B + 12));
  UINTN        Depth  = 0;
  BOOLEAN      InCh   = FALSE;
  UINTN        ChDep  = 0;
  UINTN        Hidden = 0, Shown = 0;

  for (UINTN Guard = 0; Guard < 200000; Guard++) {
    UINT32  Tok = Be32 (St);
    St += 4;
    if (Tok == 1) {
      CONST CHAR8  *Name = (CONST CHAR8 *)St;
      UINTN        L     = AsciiStrLen (Name) + 1;
      Depth++;
      if ((Depth == 2) && (AsciiStrCmp (Name, "chosen") == 0)) {
        InCh  = TRUE;
        ChDep = Depth;
      }

      St += (L + 3) & ~3U;
    } else if (Tok == 2) {
      if (InCh && (Depth == ChDep)) {
        InCh = FALSE;
      }

      Depth--;
    } else if (Tok == 3) {
      UINT32       Len  = Be32 (St);
      CONST CHAR8  *Nm  = Str + Be32 (St + 4);
      CONST UINT8  *Val = St + 8;
      St += 8 + ((Len + 3) & ~3U);
      if (InCh) {
        if (AsciiStrCmp (Nm, "bootargs") == 0) {
          CHAR8   Tk[160];
          UINTN   T = 0;
          Print (L"bootargs tokens:");
          for (UINT32 K = 0; K <= Len; K++) {
            CHAR8  C = (K < Len) ? (CHAR8)Val[K] : 0;
            if ((C == ' ') || (C == 0)) {
              if (T > 0) {
                Tk[T] = 0;
                if (AsciiStrCmp (Tk, "skip_initramfs") == 0) {
                  // s-boot adds this for system-as-root boots: the kernel would then ignore our ramdisk. Blank it in place (same length).
                  for (UINTN X = 0; X < T; X++) {
                    ((UINT8 *)Val)[K - T + X] = ' ';
                  }

                  Print (L"  >> skip_initramfs blanked in DTB\n");
                }

                if (AsciiStrnCmp (Tk, "androidboot.", 12) == 0 || HasSub (Tk, "serial") || HasSub (Tk, "imei") || HasSub (Tk, "mac") || HasSub (Tk, "bdaddr") || HasSub (Tk, "sn=")) {
                  Hidden++;
                } else {
                  Print (L" [%a]", Tk);
                  Shown++;
                }

                T = 0;
              }

              if (C == 0) {
                break;
              }
            } else if (T < sizeof (Tk) - 1) {
              Tk[T++] = C;
            }
          }

          Print (L"\n  (%u shown, %u hidden)\n", (UINT32)Shown, (UINT32)Hidden);
        } else if (AsciiStrCmp (Nm, "linux,initrd-start") == 0 || AsciiStrCmp (Nm, "linux,initrd-end") == 0) {
          UINT64  V = (Len == 8) ? (((UINT64)Be32 (Val) << 32) | Be32 (Val + 4)) : Be32 (Val);
          Print (L"%a = 0x%lx\n", Nm, V);
        }
      }
    } else if (Tok == 4) {
      continue;
    } else {
      break;
    }
  }
}

EFI_STATUS
EFIAPI
A50LinuxBootMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  UINT64                 Addr, Size = 0, Src = 0;
  volatile UINT64        *S, *D;
  UINT64                 N, I;
  UINT32                 W;
  EFI_STATUS             Status;
  UINTN                  MapSize, MapKey, DescSize;
  UINT32                 DescVer;
  UINT8                  MapBuf[8192];
  VOID                   *Map = MapBuf;

  Print (L"A50 Linux boot\n");

  //
  // Make the RAM below UEFI's own memory normal (cacheable) memory so aligned/unaligned copies are fast and safe. Failures are not fatal:
  // the copy below uses aligned 64-bit accesses only.
  //
  Status = gDS->AddMemorySpace (EfiGcdMemoryTypeSystemMemory, SCAN_BASE, 0x08000000ULL, EFI_MEMORY_WB);
  Print (L"AddMemorySpace(0x80000000,128M) = %r\n", Status);
  Status = gDS->SetMemorySpaceAttributes (SCAN_BASE, 0x08000000ULL, EFI_MEMORY_WB);
  Print (L"SetMemorySpaceAttributes WB = %r\n", Status);

  for (Addr = SCAN_BASE; Addr < SCAN_LIMIT; Addr += 0x1000) {
    if (*(volatile UINT64 *)(UINTN)Addr == SIGNATURE_64 ('A', '5', '0', 'L', 'I', 'N', 'U', 'X')) {
      Size = *(volatile UINT32 *)(UINTN)(Addr + 8);
      Src  = Addr + 0x1000;
      break;
    }
  }

  if (Src == 0) {
    Fail (L"A50LINUX header not found in RAM (image was not built with the kernel).");
    return EFI_NOT_FOUND;
  }

  Print (L"kernel image at 0x%lx size %lu bytes\n", Src, Size);

  if ((*(volatile UINT32 *)(UINTN)(Src + 0x38)) != SIGNATURE_32 ('A', 'R', 'M', 0x64)) {
    Fail (L"kernel Image magic missing.");
    return EFI_NOT_FOUND;
  }

  W = *(volatile UINT32 *)(UINTN)DTB_ADDR;
  if (W != 0xEDFE0DD0) {
    Fail (L"s-boot DTB at 0x8a000000 is gone (magic mismatch).");
    return EFI_NOT_FOUND;
  }

  Print (L"DTB ok (totalsize 0x%x), ramdisk magic %c%c%c%c%c%c\n",
    SwapBytes32 (*(volatile UINT32 *)(UINTN)(DTB_ADDR + 4)),
    ((volatile UINT8 *)(UINTN)INITRD_ADDR)[0], ((volatile UINT8 *)(UINTN)INITRD_ADDR)[1], ((volatile UINT8 *)(UINTN)INITRD_ADDR)[2],
    ((volatile UINT8 *)(UINTN)INITRD_ADDR)[3], ((volatile UINT8 *)(UINTN)INITRD_ADDR)[4], ((volatile UINT8 *)(UINTN)INITRD_ADDR)[5]);

  ShowChosen (DTB_ADDR);

  if (Src < KERNEL_DEST) {
    Fail (L"source below destination: refusing to copy backwards.");
    return EFI_UNSUPPORTED;
  }

  //
  // Forward copy: destination is below the source, so an ascending copy is overlap safe.
  //
  N = (Size + 7) / 8;
  S = (volatile UINT64 *)(UINTN)Src;
  D = (volatile UINT64 *)(UINTN)KERNEL_DEST;
  for (I = 0; I < N; I++) {
    D[I] = S[I];
  }

  if (*(volatile UINT32 *)(UINTN)(KERNEL_DEST + 0x38) != SIGNATURE_32 ('A', 'R', 'M', 0x64)) {
    Fail (L"copy verification failed.");
    return EFI_DEVICE_ERROR;
  }

  // v75: show s-boot's DECON window enables / channel map so the photo of this screen carries the evidence.
  Print (L"DECON DPATH0=0x%08x DPATH1=0x%08x WINEN-clear=%a\n",
         MmioRead32 (0x148b0214), MmioRead32 (0x148b0218),
#ifdef A50_CLEAR_WINEN
         "yes"
#else
         "no"
#endif
         );
  Print (L"kernel copied to 0x%lx. Jumping in 3 s...\n", (UINT64)KERNEL_DEST);
  gBS->Stall (3000000);

  Mark (0, 0xFF0000);     // red: about to leave boot services
  Status = gBS->GetMemoryMap (&MapSize, NULL, &MapKey, &DescSize, &DescVer);
  MapSize += 2 * DescSize;
  MapSize  = MIN (MapSize, sizeof (MapBuf));
  Status   = gBS->GetMemoryMap (&MapSize, (EFI_MEMORY_DESCRIPTOR *)Map, &MapKey, &DescSize, &DescVer);
  if (!EFI_ERROR (Status)) {
    Status = gBS->ExitBootServices (ImageHandle, MapKey);
  }

  if (EFI_ERROR (Status)) {
    Fail (L"ExitBootServices failed.");
    return Status;
  }

  //
  // No UEFI services from here on. Quiesce what UEFI turned on, clean the caches, drop the MMU, enter Linux like a boot loader would.
  //
  Mark (1, 0x00FF00);     // green: ExitBootServices returned
  ArmDisableInterrupts ();
  __asm__ volatile ("msr cntp_ctl_el0, xzr\n msr cntv_ctl_el0, xzr\n isb" ::: "memory");
  MmioWrite32 (GICC_BASE, 0);
  MmioWrite32 (GICD_BASE, 0);
  Mark (2, 0xFFFF00);     // yellow: GIC/timers off, about to clean caches
  CleanInvalidateAll ();
  Mark (3, 0x00FFFF);     // cyan: caches cleaned
  ArmDisableMmu ();
  ArmDisableDataCache ();
  ArmInvalidateInstructionCache ();
  ArmDisableInstructionCache ();
  ArmInvalidateTlb ();
  __asm__ volatile ("dsb sy\n isb" ::: "memory");

  // v54: stop DECON's per-TE frame trigger so no display master reads the framebuffer through the kernel's SysMMU (v51 log:
  // "exynos-sysmmu 14820000 READ PAGE FAULT at 0xca52c200" -> panic). s-boot leaves HW_TRIG_EN=0, HW_TRIG_MASK=1 (0x3010); our stage0 set HW_TRIG_EN.
  MmioWrite32 (0x148b0070, (MmioRead32 (0x148b0070) & ~0x1U) | 0x10U);
#ifdef A50_CLEAR_WINEN
  // v75 (hypothesis, UNVERIFIED): s-boot leaves DECON window 3 enabled (DATA_PATH_CONTROL_0 bit12) mapped to IDMA channel 2
  // (DATA_PATH_CONTROL_1 = 0x2000), whose base is 0xca000000 (physical). Once the kernel re-enables the trigger, that DMA reads
  // 0xca... through the DPU SysMMU and faults ("Unrecoverable System MMU Fault"). Clear all four WIN_EN bits (shadow register;
  // the kernel reprograms the windows itself on unblank/pan). Only DATA_PATH_CONTROL_0 bits 0,4,8,12 are touched.
  MmioWrite32 (0x148b0214, MmioRead32 (0x148b0214) & ~0x1111U);
#endif
  Mark (4, 0xFFFFFF);     // white: MMU/caches off, branching to the kernel now
  ((LINUX_ENTRY)(UINTN)KERNEL_DEST)(DTB_ADDR, 0, 0, 0);

  for ( ; ;) {
  }
}
