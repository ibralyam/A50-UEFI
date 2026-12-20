/** @file
  Adds the "Boot Linux (kernel from boot.img)" entry to the boot menu: an FV file boot option pointing at A50LinuxBoot.efi
  (same method ArmPkg's PlatformBm uses for the UEFI Shell).
**/
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/DebugLib.h>
#include <Protocol/LoadedImage.h>

STATIC CONST EFI_GUID  mLogGuid = { 0x7d1c0a50, 0xa50b, 0x4a50, { 0x8c, 0x3e, 0x50, 0xa5, 0xa5, 0x0a, 0x50, 0x12 } };
STATIC CONST EFI_GUID  mLinuxBootGuid = { 0x7d1c0a50, 0xa50b, 0x4a50, { 0x8c, 0x3e, 0x50, 0xa5, 0xa5, 0x0a, 0x50, 0x10 } };

STATIC
VOID
AddOption (
  IN EFI_HANDLE     DeviceHandle,
  IN CONST EFI_GUID *FileGuid,
  IN CONST CHAR16   *Name,
  IN BOOLEAN        AutoBoot
  )
{
  EFI_STATUS                         Status;
  MEDIA_FW_VOL_FILEPATH_DEVICE_PATH  FileNode;
  EFI_DEVICE_PATH_PROTOCOL           *DevicePath;
  EFI_BOOT_MANAGER_LOAD_OPTION       NewOption;
  EFI_BOOT_MANAGER_LOAD_OPTION       *BootOptions;
  UINTN                              BootOptionCount;
  INTN                               Index;

  EfiInitializeFwVolDevicepathNode (&FileNode, FileGuid);
  DevicePath = DevicePathFromHandle (DeviceHandle);
  if (DevicePath == NULL) {
    return;
  }

  DevicePath = AppendDevicePathNode (DevicePath, (EFI_DEVICE_PATH_PROTOCOL *)&FileNode);
  Status     = EfiBootManagerInitializeLoadOption (&NewOption, LoadOptionNumberUnassigned, LoadOptionTypeBoot, AutoBoot ? LOAD_OPTION_ACTIVE : 0, (CHAR16 *)Name, DevicePath, NULL, 0);
  FreePool (DevicePath);
  if (EFI_ERROR (Status)) {
    return;
  }

  BootOptions = EfiBootManagerGetLoadOptions (&BootOptionCount, LoadOptionTypeBoot);
  Index       = EfiBootManagerFindLoadOption (&NewOption, BootOptions, BootOptionCount);
  if (Index == -1) {
    Status = EfiBootManagerAddLoadOptionVariable (&NewOption, AutoBoot ? 0 : MAX_UINTN);   // AutoBoot: active + first in BootOrder -> BDS boots it after the 5 s timeout (Esc = Vol+ & Vol- opens the menu);
    DEBUG ((DEBUG_ERROR, "A50BootEntry: added %s: %r\n", Name, Status));
  }

  EfiBootManagerFreeLoadOption (&NewOption);
  EfiBootManagerFreeLoadOptions (BootOptions, BootOptionCount);
}

EFI_STATUS
EFIAPI
A50BootEntryMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                 Status;
  EFI_LOADED_IMAGE_PROTOCOL  *LoadedImage;

  Status = gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&LoadedImage);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddOption (LoadedImage->DeviceHandle, &mLinuxBootGuid, L"Boot Linux (kernel from boot.img)",
#ifdef A50_AUTOBOOT
             TRUE
#else
             FALSE
#endif
             );
  AddOption (LoadedImage->DeviceHandle, &mLogGuid, L"Show last kernel log (debug-snapshot RAM)", FALSE);
  return EFI_SUCCESS;
}
