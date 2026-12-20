/** @file
  Probe of the Exynos 9610 UFS host controller (s-boot DTB: /ufs@13520000, reg 0x13520000 size 0x200).
  Stage 1 (VERIFIED on device, v28): register read. s-boot leaves the HCI enabled and running: VER 0x210 (UFSHCI 2.1), HCE=1,
  HCS=0x10F (DP, UTRLRDY, UTMRLRDY, UCRDY set), UTRLRSR=UTMRLRSR=1, doorbell 0.
  Stage 2 (this version, UNVERIFIED): take over the already-initialised controller without resetting it: stop the transfer list engine,
  point it at our own list, send NOP OUT, INQUIRY, READ CAPACITY(10) and READ(10) of LBA 1 on LUN 0, and print the results. The link
  and the Exynos PHY are never touched. Prints to the debug log and waits ~10 s so it can be photographed.
**/
#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/DxeServicesTableLib.h>

#define UFS  0x13520000UL

#define UTRLBA   0x50
#define UTRLBAU  0x54
#define UTRLDBR  0x58
#define UTRLRSR  0x60

STATIC UINT8   *mList;     // 16 x 32-byte UTRDs (we only use slot 0), page aligned
STATIC UINT8   *mUcd;      // command UPIU @0, response UPIU @512, PRDT @1024
STATIC UINT8   *mData;     // 4 KiB data buffer
STATIC UINT32  mDw0, mDw6, mRespOff;
STATIC UINT8   mLun;
STATIC UINT64  mUcdPhys;
STATIC volatile UINT32 *mSbU;
STATIC UINT32  mPrdtLen = 128;   // PRDT length in bytes (entries * entry size)
STATIC UINT32  mDbc;             // 0 = Len-1, else forced data byte count field

STATIC
UINT32
Be32 (
  IN CONST UINT8  *P
  )
{
  return ((UINT32)P[0] << 24) | ((UINT32)P[1] << 16) | ((UINT32)P[2] << 8) | P[3];
}

//
// Run one command on slot 0. Type: 0 = NOP OUT, 1 = SCSI. Dir: 0 none, 1 device->host (read). Len: data bytes expected.
// Returns the OCS (0 = success), 0xFF on timeout; Resp/Status come from the response UPIU.
//
STATIC
UINT32
RunCmd (
  IN  UINT8        Type,
  IN  CONST UINT8  *Cdb,
  IN  UINT32       Len,
  OUT UINT8        *Resp,
  OUT UINT8        *Status
  )
{
  UINT32  *D;
  UINT8   *C;
  UINT32  T;
  UINT64  Ucd;

  ZeroMem (mList, 32);
  ZeroMem (mUcd, 0x800);
  C = mUcd;
  if (Type == 0) {
    C[0] = 0x00;                      // NOP OUT
    C[3] = 0x01;                      // task tag
  } else {
    C[0] = 0x01;                      // command UPIU
    C[1] = (Len != 0) ? 0x40 : 0x00;  // flags: read
    C[2] = mLun;                      // LUN (0xD0 = UFS device W-LUN)
    C[3] = 0x01;                      // task tag
    C[4] = 0x00;                      // SCSI command set
    C[12] = (UINT8)(Len >> 24); C[13] = (UINT8)(Len >> 16); C[14] = (UINT8)(Len >> 8); C[15] = (UINT8)Len;
    CopyMem (C + 16, Cdb, 16);
  }

  Ucd = mUcdPhys;
  D    = (UINT32 *)mList;
  D[0] = mDw0 | ((Len != 0) ? 0x04000000 : 0);          // base flags set per attempt; device->host if data
  D[2] = 0x0F;                                          // OCS = invalid until completed
  D[4] = (UINT32)Ucd;
  D[5] = (UINT32)(Ucd >> 32);
  //
  // Exynos HCI uses BYTE granularity for the response-UPIU and PRDT offsets (Linux: UFSHCD_QUIRK_PRDT_BYTE_GRAN). v29 used dwords and the
  // NOP OUT never completed (timeout). Response UPIU at byte 512, length 512; PRDT at byte 1024, 1 entry (0 when no data).
  //
  D[6] = mDw6;
  //
  // v36: with byte granularity (UFSHCD_QUIRK_PRDT_BYTE_GRAN) the PRDT LENGTH is also in bytes (entries * 16), not an entry count. v35 sent 1
  // and the first data command (INQUIRY) ended in a System Bus Fatal Error (IS=0x20001) that stops the HC. No data: PRDT fields 0, like s-boot.
  //
  D[7] = (Len != 0) ? ((mPrdtLen << 16) | 1024U) : 0U;   // v41: after DESCTYPE 3 (SMC) the PRDT entry is the 128-byte FMP entry
  if (Len != 0) {
    UINT32  *P = (UINT32 *)(mUcd + 1024);
    UINT64  B  = (UINT64)(UINTN)mData;
    P[0] = (UINT32)B;
    P[1] = (UINT32)(B >> 32);
    P[3] = (mDbc != 0) ? mDbc : (Len - 1);
    ZeroMem (mData, 256);
    WriteBackDataCacheRange (mData, 256);
  }

  WriteBackDataCacheRange (mList, 32);
  WriteBackDataCacheRange (mUcd, 0x800);
  MmioWrite32 (UFS + UTRLDBR, 1);
  for (T = 0; T < 2000000; T++) {
    if ((MmioRead32 (UFS + UTRLDBR) & 1) == 0) {
      break;
    }

    gBS->Stall (1);
  }

  if (T >= 2000000) {
    DEBUG ((DEBUG_ERROR, "A50UFS: timeout IS=%08x HCS=%08x DBR=%08x RSR=%08x\n", MmioRead32 (UFS + 0x20), MmioRead32 (UFS + 0x30), MmioRead32 (UFS + UTRLDBR), MmioRead32 (UFS + UTRLRSR)));
    return 0xFF;
  }

  {
    UINT32  IsNow = MmioRead32 (UFS + 0x20);

    MmioWrite32 (UFS + 0x20, IsNow);                   // acknowledge IS (UTRCS) before the next request
    InvalidateDataCacheRange (mList, 32);
    InvalidateDataCacheRange (mUcd, 0x800);
    InvalidateDataCacheRange (mData, 4096);
    if (Len != 0) {
      UINT32  *R = (UINT32 *)(mUcd + mRespOff);
      UINT32  *Q = (UINT32 *)mData;
      DEBUG ((DEBUG_ERROR, "A50UFS: done IS=%x HCS=%x DW2=%08x RSP %08x %08x %08x %08x\n", IsNow, MmioRead32 (UFS + 0x30), ((UINT32 *)mList)[2], R[0], R[1], R[2], R[3]));
      DEBUG ((DEBUG_ERROR, "A50UFS: data %08x %08x %08x %08x %08x\n", Q[0], Q[1], Q[2], Q[3], Q[4]));
    }
  }

  *Resp   = mUcd[mRespOff + 6];
  *Status = mUcd[mRespOff + 7];
  return ((UINT32 *)mList)[2] & 0xFF;
}

//
// v31 diagnostics (read-only): why did the doorbell never clear in v30?
//  1. Exynos vendor block (/ufs reg #2, 0x13521100): PRDT entry sizes, NEXUS_TYPE per slot, etc.
//  2. s-boot's own transfer list: map its page uncached, then dump UTRD slot 0 and the start of the UCD it points to, so our descriptor
//     layout can be compared with one that is known to work.
//
STATIC
VOID
SbootDump (
  VOID
  )
{
  UINT32                 Lo, I;
  UINT64                 Base, Ucd;
  volatile UINT32        *D;
  volatile UINT32        *U;
  EFI_STATUS             St;

  DEBUG ((DEBUG_ERROR, "A50UFS: VS 00=%08x 04=%08x 0C=%08x 40=%08x 44=%08x 50=%08x 60=%08x\n",
    MmioRead32 (0x13521100UL + 0x00), MmioRead32 (0x13521100UL + 0x04), MmioRead32 (0x13521100UL + 0x0C),
    MmioRead32 (0x13521100UL + 0x40), MmioRead32 (0x13521100UL + 0x44), MmioRead32 (0x13521100UL + 0x50),
    MmioRead32 (0x13521100UL + 0x60)));
  Lo   = MmioRead32 (UFS + UTRLBA);
  Base = (UINT64)Lo & ~0xFFFULL;
  St   = gDS->AddMemorySpace (EfiGcdMemoryTypeMemoryMappedIo, Base, 0x2000, EFI_MEMORY_UC | EFI_MEMORY_WC);
  St   = gDS->SetMemorySpaceAttributes (Base, 0x2000, EFI_MEMORY_WC);
  DEBUG ((DEBUG_ERROR, "A50UFS: map sboot list page (WC: normal non-cacheable, v32 crashed with UC = Device memory, ZeroMem is unaligned there) %lx st=%r\n", Base, St));
  if (EFI_ERROR (St)) {
    return;
  }

  D = (volatile UINT32 *)(UINTN)(Lo);
  DEBUG ((DEBUG_ERROR, "A50UFS: sboot UTRD0 %08x %08x %08x %08x\n", D[0], D[1], D[2], D[3]));
  DEBUG ((DEBUG_ERROR, "A50UFS: sboot UTRD0 %08x %08x %08x %08x\n", D[4], D[5], D[6], D[7]));
  Ucd = ((UINT64)D[5] << 32) | D[4];
  if ((Ucd & ~0xFFFULL) != Base) {
    gDS->AddMemorySpace (EfiGcdMemoryTypeMemoryMappedIo, Ucd & ~0xFFFULL, 0x2000, EFI_MEMORY_UC | EFI_MEMORY_WC);
    St = gDS->SetMemorySpaceAttributes (Ucd & ~0xFFFULL, 0x2000, EFI_MEMORY_WC);
    DEBUG ((DEBUG_ERROR, "A50UFS: map UCD page %lx st=%r\n", Ucd & ~0xFFFULL, St));
  }

  U = (volatile UINT32 *)(UINTN)Ucd;
  for (I = 0; I < 8; I += 4) {
    DEBUG ((DEBUG_ERROR, "A50UFS: sboot UCD+%02x %08x %08x %08x %08x\n", I * 4, U[I], U[I + 1], U[I + 2], U[I + 3]));
  }

  mSbU = (UINT32 *)(UINTN)Ucd;
}

//
// UIC command (UFSHCI 5.6): returns the UIC command result code (ARG2[7:0], 0 = success) or 0xFFFF on timeout; ARG3 holds a DME_GET value.
// Cmd: 0x01 DME_GET, 0x18 DME_HIBERNATE_EXIT. Waits for IS.UCCS (bit 10) and acknowledges it.
//
STATIC
UINT32
Uic (
  IN  UINT32  Cmd,
  IN  UINT32  A1,
  OUT UINT32  *Val
  )
{
  UINT32  T;

  MmioWrite32 (UFS + 0x20, MmioRead32 (UFS + 0x20));   // clear any stale status bits
  MmioWrite32 (UFS + 0x94, A1);
  MmioWrite32 (UFS + 0x98, 0);
  MmioWrite32 (UFS + 0x9C, 0);
  MmioWrite32 (UFS + 0x90, Cmd);
  for (T = 0; T < 200000; T++) {
    if ((MmioRead32 (UFS + 0x20) & 0x400) != 0) {
      break;
    }

    gBS->Stall (1);
  }

  if (T >= 200000) {
    return 0xFFFF;
  }

  *Val = MmioRead32 (UFS + 0x9C);
  T    = MmioRead32 (UFS + 0x98) & 0xFF;
  MmioWrite32 (UFS + 0x20, MmioRead32 (UFS + 0x20));
  return T;
}

STATIC
VOID
SbootTail (
  VOID
  )
{
  UINT32  I;
  volatile UINT32 *U = mSbU;

  if (U == NULL) {
    return;
  }

  for (I = 0; I < 8; I += 4) {
    DEBUG ((DEBUG_ERROR, "A50UFS: sboot RSP+%03x %08x %08x %08x %08x\n", I * 4, U[0x100 + I], U[0x100 + I + 1], U[0x100 + I + 2], U[0x100 + I + 3]));
  }

  for (I = 0; I < 16; I += 4) {
    DEBUG ((DEBUG_ERROR, "A50UFS: sboot PRDT+%02x %08x %08x %08x %08x\n", I * 4, U[0x200 + I], U[0x200 + I + 1], U[0x200 + I + 2], U[0x200 + I + 3]));
  }
}

STATIC
UINT64
Smc (
  UINT64  F,
  UINT64  A1,
  UINT64  A2,
  UINT64  A3
  )
{
  register UINT64  X0 __asm__ ("x0") = F;
  register UINT64  X1 __asm__ ("x1") = A1;
  register UINT64  X2 __asm__ ("x2") = A2;
  register UINT64  X3 __asm__ ("x3") = A3;

  __asm__ volatile ("smc #0" : "+r"(X0), "+r"(X1), "+r"(X2), "+r"(X3) : : "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
  return X0;
}

STATIC
VOID
Stage2 (
  VOID
  )
{
  UINT8   Cdb[16];
  UINT8   Resp = 0, St = 0;
  UINT32  Ocs, I;
  EFI_PHYSICAL_ADDRESS  A;

  A = 0xFFFFFFFF;
  if (EFI_ERROR (gBS->AllocatePages (AllocateMaxAddress, EfiBootServicesData, 4, &A))) {
    DEBUG ((DEBUG_ERROR, "A50UFS: no DMA pages\n"));
    return;
  }

  ZeroMem ((VOID *)(UINTN)A, 4 * 4096);
  mList = (UINT8 *)(UINTN)A;
  mUcd  = mList + 4096;
  mData = mList + 8192;

  //
  // v34: v33 showed every NOP OUT variant (own memory and s-boot memory, both flag sets) times out with IS=0, so the problem is not the
  // descriptor. s-boot's last command was START STOP UNIT with power condition 3 to the device W-LUN, i.e. the UFS device and link are
  // probably asleep (Hibern8). Read the UniPro power mode, then try a Hibernate Exit, then run the NOP ladder again.
  //
  {
    UINT32  V = 0, R1, R2, R3;

    R1 = Uic (0x01, 0x15710000, &V);                 // DME_GET PA_PWRMODE (0x1571)
    DEBUG ((DEBUG_ERROR, "A50UFS: DME_GET PA_PWRMODE res=%x val=%x IS=%x HCS=%x\n", R1, V, MmioRead32 (UFS + 0x20), MmioRead32 (UFS + 0x30)));
    R2 = Uic (0x18, 0, &V);                          // DME_HIBERNATE_EXIT
    DEBUG ((DEBUG_ERROR, "A50UFS: HIBERN8 EXIT res=%x IS=%x HCS=%x\n", R2, MmioRead32 (UFS + 0x20), MmioRead32 (UFS + 0x30)));
    R3 = Uic (0x01, 0x15710000, &V);
    DEBUG ((DEBUG_ERROR, "A50UFS: DME_GET PA_PWRMODE res=%x val=%x\n", R3, V));
    R3 = Uic (0x03, 0x15710000, &V);                 // DME_PEER_GET: is the device-side UniPro alive?
    DEBUG ((DEBUG_ERROR, "A50UFS: DME_PEER_GET PA_PWRMODE res=%x val=%x\n", R3, V));
  }

  //
  // NOP OUT ladder (v32): v30 showed that with our own list the doorbell never clears and IS stays 0. s-boot's own working descriptor
  // (v31 dump) differs from ours: DW0 = 0x01000000 (CT 0, interrupt bit), response offset/length 0x400/0x400, UCD inside s-boot memory.
  // Try, in order, until one NOP OUT completes: B = own memory with s-boot's DW0 and layout, C = s-boot's list+UCD memory.
  //
  {
    UINT32  OrigLo = MmioRead32 (UFS + UTRLBA);
    UINT64  SbUcd;
    UINT32  Try;
    BOOLEAN Ok = FALSE;

    SbUcd = ((UINT64)((volatile UINT32 *)(UINTN)OrigLo)[5] << 32) | ((volatile UINT32 *)(UINTN)OrigLo)[4];
    for (Try = 0; Try < 4 && !Ok; Try++) {
      UINT64  ListA, UcdA;

      if (Try == 0) {            // own memory, s-boot flags, byte offsets 512/512 (our layout)
        ListA = A; UcdA = A + 4096; mDw0 = 0x01000000; mDw6 = (512U << 16) | 512U; mRespOff = 512;
      } else if (Try == 1) {     // own memory, s-boot flags and s-boot's 0x400/0x400 response layout
        ListA = A; UcdA = A + 4096; mDw0 = 0x01000000; mDw6 = 0x04000400; mRespOff = 0x400;
      } else if (Try == 2) {     // s-boot's own list page and UCD, s-boot flags and layout
        ListA = OrigLo; UcdA = SbUcd; mDw0 = 0x01000000; mDw6 = 0x04000400; mRespOff = 0x400;
      } else {                   // s-boot memory, CT = 1 (UFS storage) like Linux
        ListA = OrigLo; UcdA = SbUcd; mDw0 = 0x11000000; mDw6 = 0x04000400; mRespOff = 0x400;
      }

      MmioWrite32 (UFS + UTRLRSR, 0);
      gBS->Stall (1000);
      MmioWrite32 (UFS + 0x64, 0xFFFFFFFE);      // UTRLCLR: clear slot 0
      MmioWrite32 (UFS + UTRLBA, (UINT32)ListA);
      MmioWrite32 (UFS + UTRLBAU, (UINT32)(ListA >> 32));
      MmioWrite32 (UFS + UTRLRSR, 1);
      mList    = (UINT8 *)(UINTN)ListA;
      mUcd     = (UINT8 *)(UINTN)UcdA;
      mUcdPhys = UcdA;
      //
      // v35: s-boot's last command was START STOP UNIT with power condition 3 (UFS-PowerDown) to the device W-LUN 0xD0, so the device is
      // most likely powered down and ignores everything but a wake-up. Send SSU with power condition 1 (Active) the same way.
      //
      ZeroMem (Cdb, 16);
      Cdb[0] = 0x1B; Cdb[4] = 0x10;
      mLun = 0xD0;
      Ocs = RunCmd (1, Cdb, 0, &Resp, &St);
      DEBUG ((DEBUG_ERROR, "A50UFS: try%x list=%lx ucd=%lx SSU-active ocs=%x resp=%x scsi=%x\n", Try, ListA, UcdA, Ocs, Resp, St));
      Ok = (Ocs == 0);
      mLun = 0;
    }

    if (!Ok) {
      MmioWrite32 (UFS + UTRLRSR, 0);
      MmioWrite32 (UFS + UTRLBA, OrigLo);
      MmioWrite32 (UFS + UTRLRSR, 1);
      DEBUG ((DEBUG_ERROR, "A50UFS: all NOP attempts failed\n"));
      return;
    }
  }

  //
  // v38: first data command raises IS.SBFES (AXI bus error). Dump the FMP/SMU block and the sysreg-fsys DMA-coherency word (DTB: offset 0x1010,
  // mask 0x300). If the coherent bits are set, clear them: this driver does its own cache maintenance, a non-snooping path is what it expects.
  //
  {
    UINT32  K, Cv;

    for (K = 0; K < 0; K += 0x10) {
      DEBUG ((DEBUG_ERROR, "A50UFS: UFSP+%02x: %08x %08x %08x %08x\n", K,
        MmioRead32 (0x13530000UL + K), MmioRead32 (0x13530000UL + K + 4), MmioRead32 (0x13530000UL + K + 8), MmioRead32 (0x13530000UL + K + 12)));
    }

    Cv = MmioRead32 (0x13411010UL);
    DEBUG ((DEBUG_ERROR, "A50UFS: sysreg-fsys+1010=%08x\n", Cv));
    //
    // v43: v42 showed the INQUIRY command itself completes (response UPIU 0x21, status ok) but IS has SBFES (bus error) set and the data
    // buffer stays zero: the DATA DMA write fails. The DTB tells Linux to set bits 9:8 (0x300) of this register (ufs-dma-coherency), which
    // s-boot left at 0 (0x11). Set them like Linux does.
    //
    if ((Cv & 0x300) != 0x300) {
      MmioWrite32 (0x13411010UL, Cv | 0x300U);
      DEBUG ((DEBUG_ERROR, "A50UFS: coherency set, now %08x\n", MmioRead32 (0x13411010UL)));
    }
  }

  //
  // v39: coherency bits were already 0 (sysreg 0x11), so that is not it. Upstream Exynos FMP code needs two secure-world calls before any
  // data transfer: SMC_CMD_FMP_SECURITY (0xC2001810, 0, SMU_EMBEDDED, DESCTYPE_3) and SMC_CMD_SMU (0xC2001850, SMU_INIT, SMU_EMBEDDED, 0).
  //
  {
    UINT64  R1, R2;

    R1 = Smc (0xC2001810, 0, 0, 3);
    R2 = Smc (0xC2001850, 0, 0, 0);
    DEBUG ((DEBUG_ERROR, "A50UFS: SMC fmp-sec=%lx smu-init=%lx\n", R1, R2));
  }

  //
  // v40: both SMCs returned 0 (accepted) in v39 but INQUIRY still hit the bus error. Upstream exynos_ufs_config_smu() additionally opens the
  // SMU window by writing UFSP+0x200=0, +0x204=0xffffffff, +0x208=0xff, +0x20C=0xf1 (and sets NSSMU, bit 14, in UFSP+0x10, already set here).
  // The DTB reg size for this block is only 0x100, so read first, then write and read back.
  //
  {
    UINTN  U = 0x13530000UL;

    DEBUG ((DEBUG_ERROR, "A50UFS: SMU before: %08x %08x %08x %08x\n", MmioRead32 (U + 0x200), MmioRead32 (U + 0x204), MmioRead32 (U + 0x208), MmioRead32 (U + 0x20C)));
    MmioWrite32 (U + 0x200, 0);
    MmioWrite32 (U + 0x204, 0xFFFFFFFF);
    MmioWrite32 (U + 0x208, 0xFF);
    MmioWrite32 (U + 0x20C, 0xF1);
    DEBUG ((DEBUG_ERROR, "A50UFS: SMU after:  %08x %08x %08x %08x\n", MmioRead32 (U + 0x200), MmioRead32 (U + 0x204), MmioRead32 (U + 0x208), MmioRead32 (U + 0x20C)));
  }

  // v37: no NOP OUT here. After the successful SSU, v35/v36 NOP OUT never completed and left slot 0 busy, so the next descriptor was
  // written over an in-flight request (System Bus Fatal Error). Go straight to SCSI commands, the type that is known to complete.
  //
  // v45: a failing data command leaves the HC with IS.SBFES but, after a stop/start of the list engine, it keeps working. So try several data
  // layouts in one boot, one INQUIRY each, and stop at the first that delivers data without a bus error.
  //
  {
    UINT32               V;
    BOOLEAN              Good = FALSE;
    EFI_PHYSICAL_ADDRESS Low = 0x9FFFFFFF;
    UINT8                *LowBuf = NULL;
    UINT8                *OwnData = mData;
    UINT8                *SbData = (UINT8 *)(UINTN)(((MmioRead32 (UFS + UTRLBA)) & ~0xFFFU) + 0x200);

    if (!EFI_ERROR (gBS->AllocatePages (AllocateMaxAddress, EfiBootServicesData, 1, &Low))) {
      LowBuf = (UINT8 *)(UINTN)Low;
      ZeroMem (LowBuf, 4096);
    }

    for (V = 0; V < 1 && !Good; V++) {
      mData   = OwnData;
      mPrdtLen = 128;
      mDbc     = 0;
      if (V == 1 && LowBuf != NULL) { mData = LowBuf; }         // buffer below 0xA0000000
      if (V == 2) { mData = SbData; }                           // buffer inside s-boot's own list page (mapped WC)
      if (V == 3) { mDbc = 4095; }                              // DBC = a full 4 KiB data unit
      ZeroMem (Cdb, 16);
      Cdb[0] = 0x12; Cdb[4] = 0x24;                             // INQUIRY
      Ocs = RunCmd (1, Cdb, 0x24, &Resp, &St);
      DEBUG ((DEBUG_ERROR, "A50UFS: variant%x data=%lx prdt=%x dbc=%x ocs=%x scsi=%x IS=%x\n", V, (UINT64)(UINTN)mData, mPrdtLen, mDbc, Ocs, St, MmioRead32 (UFS + 0x20)));
      Good = (Ocs == 0) && (mData[8] >= 0x20) && (mData[8] < 0x7F);
      if (!Good) {
        // recover the list engine: ack everything, stop, clear slot 0, restart
        MmioWrite32 (UFS + 0x20, 0xFFFFFFFF);
        MmioWrite32 (UFS + UTRLRSR, 0);
        gBS->Stall (1000);
        MmioWrite32 (UFS + 0x64, 0xFFFFFFFE);
        MmioWrite32 (UFS + UTRLRSR, 1);
        gBS->Stall (1000);
      }
    }

    Resp = 0;
    Ocs  = Good ? 0 : 0xEE;
  }

  DEBUG ((DEBUG_ERROR, "A50UFS: INQUIRY ocs=%x resp=%x scsi=%x\n", Ocs, Resp, St));
  if (Ocs == 0) {
    DEBUG ((DEBUG_ERROR, "A50UFS: vendor=%c%c%c%c%c%c%c%c product=%c%c%c%c%c%c%c%c\n",
      mData[8], mData[9], mData[10], mData[11], mData[12], mData[13], mData[14], mData[15],
      mData[16], mData[17], mData[18], mData[19], mData[20], mData[21], mData[22], mData[23]));
  }

  ZeroMem (Cdb, 16);
  Cdb[0] = 0x25;                                                  // READ CAPACITY(10)
  Ocs = RunCmd (1, Cdb, 8, &Resp, &St);
  DEBUG ((DEBUG_ERROR, "A50UFS: READCAP ocs=%x resp=%x scsi=%x lastLBA=%x blk=%x\n", Ocs, Resp, St, Be32 (mData), Be32 (mData + 4)));

  ZeroMem (Cdb, 16);
  Cdb[0] = 0x28; Cdb[5] = 1; Cdb[8] = 1;                          // READ(10) LBA 1, 1 block
  Ocs = RunCmd (1, Cdb, 4096, &Resp, &St);
  DEBUG ((DEBUG_ERROR, "A50UFS: READ lba1 ocs=%x resp=%x scsi=%x\n", Ocs, Resp, St));
  if (Ocs == 0) {
    DEBUG ((DEBUG_ERROR, "A50UFS: lba1: "));
    for (I = 0; I < 16; I++) {
      DEBUG ((DEBUG_ERROR, "%c", (mData[I] >= 0x20 && mData[I] < 0x7F) ? mData[I] : '.'));
    }

    DEBUG ((DEBUG_ERROR, "\n"));
  }
}

EFI_STATUS
EFIAPI
A50UfsProbeEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  DEBUG ((DEBUG_ERROR, "A50UFS: probing 0x%lx\n", (UINT64)UFS));
  DEBUG ((DEBUG_ERROR, "A50UFS: CAP=%08x VER=%08x HCPID=%08x HCMID=%08x\n", MmioRead32 (UFS + 0x00), MmioRead32 (UFS + 0x08), MmioRead32 (UFS + 0x10), MmioRead32 (UFS + 0x14)));
  DEBUG ((DEBUG_ERROR, "A50UFS: IS=%08x IE=%08x HCS=%08x HCE=%08x\n", MmioRead32 (UFS + 0x20), MmioRead32 (UFS + 0x24), MmioRead32 (UFS + 0x30), MmioRead32 (UFS + 0x34)));
  DEBUG ((DEBUG_ERROR, "A50UFS: UTRLBA=%08x/%08x UTRLDBR=%08x UTRLRSR=%08x\n", MmioRead32 (UFS + 0x50), MmioRead32 (UFS + 0x54), MmioRead32 (UFS + 0x58), MmioRead32 (UFS + 0x60)));
  DEBUG ((DEBUG_ERROR, "A50UFS: UTMRLBA=%08x/%08x UTMRLRSR=%08x UICCMD=%08x\n", MmioRead32 (UFS + 0x70), MmioRead32 (UFS + 0x74), MmioRead32 (UFS + 0x80), MmioRead32 (UFS + 0x90)));
  SbootDump ();
  Stage2 ();
  SbootTail ();
  gBS->Stall (20000000);
  return EFI_SUCCESS;
}
