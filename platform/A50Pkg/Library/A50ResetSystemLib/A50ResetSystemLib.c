/** @file
  ResetSystem through the Exynos 9610 PMU. The Samsung PSCI firmware is v0.1 and has no SYSTEM_RESET/SYSTEM_OFF,
  and the minimal DTB the shim hands to EDK2 has no /psci node either.

  Reset path VERIFIED on a real SM-A505F from stage0: INFORM2 byte16 = 0x4E, INFORM3 = 0x12345674 (recovery), then
  PMU SWRESET -> lands in TWRP. Cold and warm reset therefore reboot into recovery for now: the INFORM3 value for a
  plain Android boot is not verified yet, and recovery is the safe landing place while this firmware is experimental.
  Shutdown uses PS_HOLD_CONTROL bit 8 (offset from the Mint kernel's sec_ext.h); NOT verified - if the phone is
  still running afterwards we fall back to the recovery reset.
**/
#include <Base.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/TimerLib.h>
#include <Library/ResetSystemLib.h>

#define PMU_BASE             0x11860000ULL
#define PMU_SWRESET          (PMU_BASE + 0x400)
#define PMU_INFORM2          (PMU_BASE + 0x808)
#define PMU_INFORM3          (PMU_BASE + 0x80C)
#define PMU_PS_HOLD_CONTROL  (PMU_BASE + 0x330C)

#define INFORM3_RECOVERY  0x12345674U

STATIC VOID
RebootToRecovery (
  VOID
  )
{
  UINT32  M;

  M = MmioRead32 (PMU_INFORM2);
  M = (M & ~(0xFFU << 16)) | (0x4EU << 16);
  MmioWrite32 (PMU_INFORM2, M);
  MmioWrite32 (PMU_INFORM3, INFORM3_RECOVERY);
  MemoryFence ();
  MmioWrite32 (PMU_SWRESET, 1);
  CpuDeadLoop ();
}

VOID
EFIAPI
ResetCold (
  VOID
  )
{
  RebootToRecovery ();
}

VOID
EFIAPI
ResetWarm (
  VOID
  )
{
  RebootToRecovery ();
}

VOID
EFIAPI
ResetShutdown (
  VOID
  )
{
  UINT32  V;

  V = MmioRead32 (PMU_PS_HOLD_CONTROL);
  MmioWrite32 (PMU_PS_HOLD_CONTROL, V & ~(1U << 8));
  MemoryFence ();
  MicroSecondDelay (1000000);
  RebootToRecovery ();
}

VOID
EFIAPI
ResetPlatformSpecific (
  IN UINTN  DataSize,
  IN VOID   *ResetData
  )
{
  RebootToRecovery ();
}

VOID
EFIAPI
ResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  switch (ResetType) {
    case EfiResetWarm:
      ResetWarm ();
      break;
    case EfiResetCold:
      ResetCold ();
      break;
    case EfiResetShutdown:
      ResetShutdown ();
      break;
    default:
      ResetPlatformSpecific (DataSize, ResetData);
      break;
  }
}
