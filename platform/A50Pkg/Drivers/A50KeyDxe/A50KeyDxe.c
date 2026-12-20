/** @file
  Hardware keys of the Galaxy A50 as a SimpleTextInput device.
  From the s-boot DTB (/gpio_keys): all three buttons are on the ALIVE pin controller 0x11850000, bank gpa1:
    pin 6 = Volume Down, pin 5 = Volume Up, pin 7 = Power.
  Register +0x44 and active-low polarity are VERIFIED on device (v25 scan). This driver only READS, never writes pin registers.
  Mapping: Vol Up -> Up arrow, Vol Down -> Down arrow, Power -> Enter.
**/
#include <Uefi.h>
#include <Protocol/SimpleTextIn.h>
#include <Protocol/SimpleTextOut.h>
#include <Protocol/DevicePath.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/PrintLib.h>
#include <Guid/GlobalVariable.h>

#define GPA1_DAT  0x11850044UL
#define PIN_VOLUP    5
#define PIN_VOLDOWN  6
#define PIN_POWER    7

STATIC EFI_GUID  mKeyVendorGuid = { 0x4a50a505, 0x0b0e, 0x4a50, { 0x8c, 0x3e, 0x50, 0xa5, 0xa5, 0x0a, 0x50, 0x02 } };

STATIC EFI_HANDLE                  mHandle;
STATIC EFI_DEVICE_PATH_PROTOCOL    *mPath;
STATIC EFI_INPUT_KEY               mQueue[16];
STATIC UINTN                       mHead, mTail;
STATIC UINT32                      mLastDat = 0xFFFFFFFF;
STATIC UINT32                      mPolls;
STATIC BOOLEAN                     mWired;
STATIC UINT32                      mPending, mPendingAge;

STATIC
VOID
Push (
  IN UINT16  Scan,
  IN CHAR16  Uni
  )
{
  UINTN  Next = (mTail + 1) % 16;

  if (Next == mHead) {
    return;
  }

  mQueue[mTail].ScanCode    = Scan;
  mQueue[mTail].UnicodeChar = Uni;
  mTail                     = Next;
}

STATIC
EFI_STATUS
EFIAPI
KeyReset (
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  IN BOOLEAN                         Ext
  )
{
  mHead = mTail = 0;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
KeyRead (
  IN  EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  OUT EFI_INPUT_KEY                   *Key
  )
{
  if (mHead == mTail) {
    return EFI_NOT_READY;
  }

  *Key  = mQueue[mHead];
  mHead = (mHead + 1) % 16;
  return EFI_SUCCESS;
}

STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL  mIn = { KeyReset, KeyRead, NULL };

STATIC
VOID
Note (
  IN CONST CHAR16  *Text
  )
{
#ifdef A50_KEY_DEBUG
  if (gST->ConOut != NULL) {
    gST->ConOut->OutputString (gST->ConOut, (CHAR16 *)Text);
  }
#endif
}

//
// Poll every 20 ms. VERIFIED on device (v25 register scan, one press of each key): the keys read through the ALIVE pin controller word
// at +0x44 (DTB bank gpa1), idle value 0xE2, active low: Vol Up = bit 5 (E2 -> C2), Vol Down = bit 6 (E2 -> A2), Power = bit 7 (E2 -> 62).
// Read-only, no pin register is written.
//
STATIC
VOID
EFIAPI
Poll (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINT32  Dat, Fell, Vol;

  mPolls++;
  Dat = MmioRead32 (GPA1_DAT) & 0xFF;
  if (mLastDat != 0xFFFFFFFF) {
    Fell = mLastDat & ~Dat;
    Vol  = (1U << PIN_VOLUP) | (1U << PIN_VOLDOWN);

    //
    // Esc = Vol Up + Vol Down together (menus need Esc to go back and the phone has no such key). A single volume press is held back for
    // 6 polls (120 ms) to see whether the other one follows; if so it becomes ESC, otherwise Up or Down.
    //
    if (mPending != 0) {
      if (Fell & Vol & ~mPending) {
        Push (SCAN_ESC, 0);
        Note (L"[key] ESC\r\n");
        mPending = 0;
        Fell    &= ~Vol;
      } else if (++mPendingAge >= 6) {
        Push ((mPending & (1U << PIN_VOLUP)) ? SCAN_UP : SCAN_DOWN, 0);
        Note ((mPending & (1U << PIN_VOLUP)) ? L"[key] UP\r\n" : L"[key] DOWN\r\n");
        mPending = 0;
      }
    } else if (Fell & Vol) {
      if ((Dat & Vol) == 0) {
        // both volume keys are low now (pressed in the same poll, or one already held): chord
        Push (SCAN_ESC, 0);
        Note (L"[key] ESC\r\n");
        Fell &= ~Vol;
      }

      if (Fell & Vol) {
        mPending    = Fell & Vol;
        mPendingAge = 0;
        Fell       &= ~Vol;
      }
    }

    if (Fell & (1U << PIN_POWER)) {
      Push (SCAN_NULL, CHAR_CARRIAGE_RETURN);
      Note (L"[key] ENTER\r\n");
    }
  }

  mLastDat = Dat;
  if (mHead != mTail) {
    gBS->SignalEvent (mIn.WaitForKey);
  }
}

//
// Same wiring problem as the console output: nothing puts our handle into ConIn, and the variable check wants NV|BS|RT.
//
STATIC
VOID
EFIAPI
WireNotify (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINT32  Attr;

  if (mWired || (mPolls < 40)) {
    return;
  }

  Attr = EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS;
  gRT->SetVariable (L"ConIn", &gEfiGlobalVariableGuid, Attr, GetDevicePathSize (mPath), mPath);
  gBS->DisconnectController (mHandle, NULL, NULL);
  gBS->ConnectController (mHandle, NULL, NULL, TRUE);
  mWired = TRUE;
  DEBUG ((DEBUG_ERROR, "A50Key: console input wired\n"));
}

EFI_STATUS
EFIAPI
A50KeyEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS          Status;
  VENDOR_DEVICE_PATH  Vendor;
  EFI_EVENT           Ev, Ev2;

  Vendor.Header.Type    = HARDWARE_DEVICE_PATH;
  Vendor.Header.SubType = HW_VENDOR_DP;
  CopyGuid (&Vendor.Guid, &mKeyVendorGuid);
  SetDevicePathNodeLength (&Vendor.Header, sizeof (Vendor));
  mPath = AppendDevicePathNode (NULL, &Vendor.Header);
  if (mPath == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = gBS->CreateEvent (EVT_NOTIFY_WAIT, TPL_NOTIFY, EfiEventEmptyFunction, NULL, &mIn.WaitForKey);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &mHandle,
                  &gEfiDevicePathProtocolGuid, mPath,
                  &gEfiSimpleTextInProtocolGuid, &mIn,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, Poll, NULL, &Ev);
  gBS->SetTimer (Ev, TimerPeriodic, 200000);        // 20 ms
  gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, WireNotify, NULL, &Ev2);
  gBS->SetTimer (Ev2, TimerPeriodic, 10000000);     // 1 s; wires once, ~2 s after boot of this driver
  return EFI_SUCCESS;
}
