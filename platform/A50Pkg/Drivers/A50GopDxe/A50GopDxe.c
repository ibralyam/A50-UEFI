/** @file
  GraphicsOutput for the Galaxy A50 panel: a single fixed mode on the scan-out buffer s-boot left running
  (DECON_F at 0x148b0000, buffer verified on device at 0xca000000, 1080x2340, stride 4320, 32 bpp).
  Blt goes through FrameBufferBltLib. There is no mode switching and no display-engine programming here.
**/
#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/DevicePath.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/FrameBufferBltLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Guid/GlobalVariable.h>
#include <Protocol/SimpleTextOut.h>

STATIC EFI_GUID  mA50GopVendorGuid = { 0x4a50a505, 0xd15b, 0x4a50, { 0x9a, 0x50, 0xa5, 0x0a, 0x50, 0xa5, 0x0a, 0x50 } };

STATIC EFI_HANDLE                            mGopHandle;
STATIC EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  mModeInfo;
STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE     mMode = {
  1, 0, &mModeInfo, sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION), 0, 0
};

//
// Virtual landscape mode (v44): the panel is a 1080x2340 portrait scan-out, but the phone is read held sideways and the text console is tiny
// at 1:1. The GOP therefore exposes a rotated, scaled virtual screen: (PhysH / SCALE) x (PhysW / SCALE) = 1170x540 at SCALE 2. All drawing goes
// to a shadow buffer; the touched rectangle is then copied to the real framebuffer rotated by 90 degrees and magnified SCALE times.
// A50_GOP_FLIP selects the rotation direction (0: virtual top edge = physical right edge as seen from the portrait orientation).
//
#ifndef A50_GOP_SCALE
#define A50_GOP_SCALE  2
#endif
#ifndef A50_GOP_FLIP
#define A50_GOP_FLIP   1
#endif

STATIC UINT32   *mShadow;
STATIC UINT32   *mPhys;
STATIC UINT32   mPhysW, mPhysH, mPhysStride;   // pixels

STATIC
UINT32
PixToWord (
  IN CONST EFI_GRAPHICS_OUTPUT_BLT_PIXEL  *P
  )
{
  if (mModeInfo.PixelFormat == PixelRedGreenBlueReserved8BitPerColor) {
    return (UINT32)P->Red | ((UINT32)P->Green << 8) | ((UINT32)P->Blue << 16);
  }

  return (UINT32)P->Blue | ((UINT32)P->Green << 8) | ((UINT32)P->Red << 16);
}

STATIC
VOID
WordToPix (
  IN  UINT32                         W,
  OUT EFI_GRAPHICS_OUTPUT_BLT_PIXEL  *P
  )
{
  if (mModeInfo.PixelFormat == PixelRedGreenBlueReserved8BitPerColor) {
    P->Red = (UINT8)W; P->Green = (UINT8)(W >> 8); P->Blue = (UINT8)(W >> 16);
  } else {
    P->Blue = (UINT8)W; P->Green = (UINT8)(W >> 8); P->Red = (UINT8)(W >> 16);
  }

  P->Reserved = 0;
}

STATIC
VOID
Flush (
  IN UINTN  X,
  IN UINTN  Y,
  IN UINTN  W,
  IN UINTN  H
  )
{
  UINTN   Vx, Vy, Dx, Dy;
  UINT32  Px;

  for (Vy = Y; Vy < Y + H; Vy++) {
    for (Vx = X; Vx < X + W; Vx++) {
      Px = mShadow[Vy * mModeInfo.HorizontalResolution + Vx];
      for (Dy = 0; Dy < A50_GOP_SCALE; Dy++) {
        for (Dx = 0; Dx < A50_GOP_SCALE; Dx++) {
#if A50_GOP_FLIP
          UINTN  Fx = mPhysW - 1 - (Vy * A50_GOP_SCALE + Dx);
          UINTN  Fy = Vx * A50_GOP_SCALE + Dy;
#else
          UINTN  Fx = Vy * A50_GOP_SCALE + Dx;
          UINTN  Fy = mPhysH - 1 - (Vx * A50_GOP_SCALE + Dy);
#endif
          mPhys[Fy * mPhysStride + Fx] = Px;
        }
      }
    }
  }
}

STATIC EFI_DEVICE_PATH_PROTOCOL  *mFullPath;
STATIC UINT32                    mTicks;
STATIC BOOLEAN                   mWired;

STATIC
EFI_STATUS
EFIAPI
GopQueryMode (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL          *This,
  IN  UINT32                                ModeNumber,
  OUT UINTN                                 *SizeOfInfo,
  OUT EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  **Info
  )
{
  if ((Info == NULL) || (SizeOfInfo == NULL) || (ModeNumber != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  *Info = AllocateCopyPool (sizeof (mModeInfo), &mModeInfo);
  if (*Info == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  *SizeOfInfo = sizeof (mModeInfo);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GopSetMode (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL  *This,
  IN  UINT32                        ModeNumber
  )
{
  if (ModeNumber != 0) {
    return EFI_UNSUPPORTED;
  }

  ZeroMem (mShadow, (UINTN)mModeInfo.HorizontalResolution * mModeInfo.VerticalResolution * 4);
  Flush (0, 0, mModeInfo.HorizontalResolution, mModeInfo.VerticalResolution);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
GopBlt (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL       *This,
  IN  EFI_GRAPHICS_OUTPUT_BLT_PIXEL      *BltBuffer  OPTIONAL,
  IN  EFI_GRAPHICS_OUTPUT_BLT_OPERATION  BltOperation,
  IN  UINTN                              SourceX,
  IN  UINTN                              SourceY,
  IN  UINTN                              DestinationX,
  IN  UINTN                              DestinationY,
  IN  UINTN                              Width,
  IN  UINTN                              Height,
  IN  UINTN                              Delta
  )
{
  UINTN   Hr = mModeInfo.HorizontalResolution;
  UINTN   Vr = mModeInfo.VerticalResolution;
  UINTN   X, Y;
  UINTN   Pitch = (Delta != 0) ? (Delta / sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL)) : Width;
  UINT32  Fill;

  if (BltOperation >= EfiGraphicsOutputBltOperationMax) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Width == 0) || (Height == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  if (BltOperation == EfiBltVideoToBltBuffer || BltOperation == EfiBltVideoToVideo) {
    if ((SourceX + Width > Hr) || (SourceY + Height > Vr)) {
      return EFI_INVALID_PARAMETER;
    }
  }

  if (BltOperation != EfiBltVideoToBltBuffer) {
    if ((DestinationX + Width > Hr) || (DestinationY + Height > Vr)) {
      return EFI_INVALID_PARAMETER;
    }
  }

  if ((BltOperation != EfiBltVideoToVideo) && (BltBuffer == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  switch (BltOperation) {
    case EfiBltVideoFill:
      Fill = PixToWord (BltBuffer);
      for (Y = 0; Y < Height; Y++) {
        for (X = 0; X < Width; X++) {
          mShadow[(DestinationY + Y) * Hr + DestinationX + X] = Fill;
        }
      }

      break;

    case EfiBltBufferToVideo:
      for (Y = 0; Y < Height; Y++) {
        for (X = 0; X < Width; X++) {
          mShadow[(DestinationY + Y) * Hr + DestinationX + X] = PixToWord (&BltBuffer[(SourceY + Y) * Pitch + SourceX + X]);
        }
      }

      break;

    case EfiBltVideoToBltBuffer:
      for (Y = 0; Y < Height; Y++) {
        for (X = 0; X < Width; X++) {
          WordToPix (mShadow[(SourceY + Y) * Hr + SourceX + X], &BltBuffer[(DestinationY + Y) * Pitch + DestinationX + X]);
        }
      }

      return EFI_SUCCESS;

    case EfiBltVideoToVideo:

      if (DestinationY > SourceY || (DestinationY == SourceY && DestinationX > SourceX)) {
        for (Y = Height; Y-- > 0;) {
          CopyMem (&mShadow[(DestinationY + Y) * Hr + DestinationX], &mShadow[(SourceY + Y) * Hr + SourceX], Width * 4);
        }
      } else {
        for (Y = 0; Y < Height; Y++) {
          CopyMem (&mShadow[(DestinationY + Y) * Hr + DestinationX], &mShadow[(SourceY + Y) * Hr + SourceX], Width * 4);
        }
      }

      break;

    default:
      return EFI_INVALID_PARAMETER;
  }

  Flush (DestinationX, DestinationY, Width, Height);
  return EFI_SUCCESS;
}

//
// Console wiring (VERIFIED on device, v23): the stock BDS adds nothing usable to ConOut here, so ConOut stays a ConSplitter with
// no GraphicsConsole child (MaxMode == 1) and nothing is drawn. Fix: set ConOut/ErrOut (NV|BS|RT - the variable check rejects
// anything else) to our GOP device path and re-connect the GOP handle so GraphicsConsole + ConSplitter bind.
// This runs once from a 1 s timer, after BDS has started, and only if the console is not already graphical.
//
STATIC
VOID
EFIAPI
TickNotify (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINT32  Attr;
  UINTN   Size;

  mTicks++;
  if (mWired || (mTicks < 2) || (gST->ConOut == NULL)) {
    return;
  }

  if ((gST->ConOut->Mode != NULL) && (gST->ConOut->Mode->MaxMode > 1)) {
    mWired = TRUE;
    return;
  }

  Attr = EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS;
  Size = GetDevicePathSize (mFullPath);
  gRT->SetVariable (L"ConOut", &gEfiGlobalVariableGuid, Attr, Size, mFullPath);
  gRT->SetVariable (L"ErrOut", &gEfiGlobalVariableGuid, Attr, Size, mFullPath);
  gBS->DisconnectController (mGopHandle, NULL, NULL);
  gBS->ConnectController (mGopHandle, NULL, NULL, TRUE);
  mWired = TRUE;
  DEBUG ((DEBUG_ERROR, "A50Gop: console wired to GOP\n"));
}

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  mGop = { GopQueryMode, GopSetMode, GopBlt, &mMode };

EFI_STATUS
EFIAPI
A50GopEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                Status;
  VENDOR_DEVICE_PATH        Vendor;
  ACPI_ADR_DEVICE_PATH      Adr;
  EFI_DEVICE_PATH_PROTOCOL  *Base;
  EFI_DEVICE_PATH_PROTOCOL  *Full;
  UINT64                    FbBase;
  UINT32                    Stride;

  FbBase = PcdGet64 (PcdFbBase);
  Stride = PcdGet32 (PcdFbStrideBytes);

  mPhysW      = PcdGet32 (PcdFbWidth);
  mPhysH      = PcdGet32 (PcdFbHeight);
  mPhysStride = Stride / 4;
  mPhys       = (UINT32 *)(UINTN)FbBase;

  mModeInfo.Version              = 0;
  mModeInfo.HorizontalResolution = mPhysH / A50_GOP_SCALE;     // virtual landscape: width = physical height
  mModeInfo.VerticalResolution   = mPhysW / A50_GOP_SCALE;
  mModeInfo.PixelsPerScanLine    = mModeInfo.HorizontalResolution;
  // word value 0xXXRRGGBB (little endian bytes B,G,R,X) unless the device config says BGR
  mModeInfo.PixelFormat = (PcdGet32 (PcdFbBgr) != 0) ? PixelRedGreenBlueReserved8BitPerColor
                                                     : PixelBlueGreenRedReserved8BitPerColor;

  mShadow = AllocateZeroPool ((UINTN)mModeInfo.HorizontalResolution * mModeInfo.VerticalResolution * 4);
  if (mShadow == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  mMode.FrameBufferBase = (UINTN)mShadow;
  mMode.FrameBufferSize = (UINTN)mModeInfo.HorizontalResolution * mModeInfo.VerticalResolution * 4;
  Status = EFI_SUCCESS;

  Vendor.Header.Type    = HARDWARE_DEVICE_PATH;
  Vendor.Header.SubType = HW_VENDOR_DP;
  CopyGuid (&Vendor.Guid, &mA50GopVendorGuid);
  SetDevicePathNodeLength (&Vendor.Header, sizeof (Vendor));

  Adr.Header.Type    = ACPI_DEVICE_PATH;
  Adr.Header.SubType = ACPI_ADR_DP;
  Adr.ADR            = ACPI_DISPLAY_ADR (1, 0, 0, 1, 0, ACPI_ADR_DISPLAY_TYPE_INTERNAL_DIGITAL, 0, 0);
  SetDevicePathNodeLength (&Adr.Header, sizeof (Adr));

  Base = AppendDevicePathNode (NULL, &Vendor.Header);
  Full = (Base != NULL) ? AppendDevicePathNode (Base, &Adr.Header) : NULL;
  if (Full == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  mFullPath = Full;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &mGopHandle,
                  &gEfiDevicePathProtocolGuid, Full,
                  &gEfiGraphicsOutputProtocolGuid, &mGop,
                  NULL
                  );
  {
    EFI_EVENT  Tick;
    gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, TickNotify, NULL, &Tick);
    gBS->SetTimer (Tick, TimerPeriodic, 10000000);
  }

  DEBUG ((DEBUG_ERROR, "A50Gop: %ux%u fb=0x%lx stride=%u -> %r\n",
          mModeInfo.HorizontalResolution, mModeInfo.VerticalResolution, FbBase, Stride, Status));
  return Status;
}
