/** @file
  Virtual memory map for the Galaxy A50 (Exynos 9610). Consumed by the ArmVirt PrePi to build the MMU tables.

  Layout (all verified on device unless noted):
    [PcdSystemMemoryBase, +Size)  DRAM given to UEFI by the shim DTB   -> write-back
    [0, SystemMemoryBase)         SoC peripherals (UART 0x13820000, GIC 0x12301000, DECON 0x148b0000, ...) -> device
    [SystemMemoryTop, FbBase)     other DRAM banks / reserved carve-outs, treated as device (not used by UEFI yet)
    [FbBase, FbEnd)               s-boot's scan-out buffer, normal non-cacheable so the display engine sees our writes
    [FbEnd, 2^PA)                 everything else -> device
**/
#include <Base.h>
#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>

#define MAX_VIRTUAL_MEMORY_MAP_DESCRIPTORS  6

VOID
ArmVirtGetMemoryMap (
  OUT ARM_MEMORY_REGION_DESCRIPTOR  **VirtualMemoryMap
  )
{
  ARM_MEMORY_REGION_DESCRIPTOR  *T;
  UINTN                         Idx;
  UINT64                        Top, MemBase, MemTop, FbStart, FbEnd;

  ASSERT (VirtualMemoryMap != NULL);

  Top     = LShiftU64 (1ULL, ArmGetPhysicalAddressBits ());
  MemBase = PcdGet64 (PcdSystemMemoryBase);
  MemTop  = MemBase + PcdGet64 (PcdSystemMemorySize);
  FbStart = PcdGet64 (PcdFbBase) & ~0xFFFULL;
  FbEnd   = (PcdGet64 (PcdFbBase) + (UINT64)PcdGet32 (PcdFbStrideBytes) * PcdGet32 (PcdFbHeight) + 0xFFFULL) & ~0xFFFULL;

  ASSERT (FbStart >= MemTop);          // framebuffer must lie above the DRAM we manage
  ASSERT (FbEnd < Top);

  T = AllocatePages (EFI_SIZE_TO_PAGES (sizeof (ARM_MEMORY_REGION_DESCRIPTOR) * MAX_VIRTUAL_MEMORY_MAP_DESCRIPTORS));
  if (T == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: out of memory\n", __func__));
    return;
  }

  Idx = 0;
  T[Idx].PhysicalBase = MemBase;  T[Idx].VirtualBase = MemBase;  T[Idx].Length = MemTop - MemBase;
  T[Idx].Attributes = ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK;
  Idx++;
  T[Idx].PhysicalBase = 0;        T[Idx].VirtualBase = 0;        T[Idx].Length = MemBase;
  T[Idx].Attributes = ARM_MEMORY_REGION_ATTRIBUTE_DEVICE;
  Idx++;
  T[Idx].PhysicalBase = MemTop;   T[Idx].VirtualBase = MemTop;   T[Idx].Length = FbStart - MemTop;
  T[Idx].Attributes = ARM_MEMORY_REGION_ATTRIBUTE_DEVICE;
  Idx++;
  T[Idx].PhysicalBase = FbStart;  T[Idx].VirtualBase = FbStart;  T[Idx].Length = FbEnd - FbStart;
  T[Idx].Attributes = ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED;
  Idx++;
  T[Idx].PhysicalBase = FbEnd;    T[Idx].VirtualBase = FbEnd;    T[Idx].Length = Top - FbEnd;
  T[Idx].Attributes = ARM_MEMORY_REGION_ATTRIBUTE_DEVICE;
  Idx++;
  T[Idx].PhysicalBase = 0;        T[Idx].VirtualBase = 0;        T[Idx].Length = 0;
  T[Idx].Attributes = (ARM_MEMORY_REGION_ATTRIBUTES)0;

  ASSERT ((Idx + 1) <= MAX_VIRTUAL_MEMORY_MAP_DESCRIPTORS);
  *VirtualMemoryMap = T;
}
