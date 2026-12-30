#include <Protocol/UsbIo.h>

// Specific to the zorn UsbConfigDxe binary pinned by build-otg.py.
// StartController at table+0x50 takes This, core number and mode.
typedef EFI_STATUS (EFIAPI *ZORN_START_USB)(VOID *, UINT32, UINT32);

STATIC UINTN
CountHostControllers (VOID)
{
  EFI_HANDLE *Handles;
  UINTN Count;

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiUsb2HcProtocolGuid,
                                          NULL, &Count, &Handles))) {
    return 0;
  }
  gBS->FreePool (Handles);
  return Count;
}

STATIC VOID
ProbeHost (VOID)
{
  STATIC EFI_GUID ConfigGuid = {
    0xE722B03F, 0xB250, 0x42CE, {0x8E,0xBD,0x5B,0xD5,0x18,0x12,0xD0,0x37}
  };
  EFI_STATUS Status;
  EFI_HANDLE *Handles;
  EFI_USB_IO_PROTOCOL *Io;
  EFI_USB_INTERFACE_DESCRIPTOR Desc;
  UINT8 *Config;
  UINTN Count, Index, Keys, Hc;
  CHAR8 Line[96];

  DrawLine (9, "OTG9 - probing USB host", COLOR_HEADER);
  Hc = CountHostControllers ();
  Status = EFI_ALREADY_STARTED;
  if (Hc == 0) {
    Status = gBS->LocateProtocol (&ConfigGuid, NULL, (VOID **)&Config);
    if (!EFI_ERROR (Status)) {
      Status = EFI_UNSUPPORTED;
      if ((*(UINT32 *)Config == 0x20001) && (*(ZORN_START_USB *)(Config + 0x50) != NULL)) {
        Status = (*(ZORN_START_USB *)(Config + 0x50))(Config, 0, 1);
      }
    }
  }

  AsciiSPrint (Line, sizeof (Line), "OTG9 - StartHost: %r", Status);
  DrawLine (10, Line, COLOR_HEADER);
  DEBUG ((DEBUG_ERROR, "[OTG9] %a\n", Line));
  for (Index = 0; Index <= 10; Index++) {
    if (Index == 4) {
      DrawLine (12, "Reconnect OTG adapter with keyboard now", COLOR_HEADER);
    }
    HostPorts (Index);
    {
      SamplePower (Index);
    }
    gBS->Stall (1000000);
  }
  Hc = CountHostControllers ();
  Keys = 0;
  Count = 0;
  if (!EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiUsbIoProtocolGuid,
                                           NULL, &Count, &Handles))) {
    for (Index = 0; Index < Count; Index++) {
      if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiUsbIoProtocolGuid, (VOID **)&Io)) &&
          !EFI_ERROR (Io->UsbGetInterfaceDescriptor (Io, &Desc)) &&
          (Desc.InterfaceClass == 3) && (Desc.InterfaceProtocol == 1)) {
        Keys++;
      }
    }
    gBS->FreePool (Handles);
  }
  AsciiSPrint (Line, sizeof (Line), "OTG9 - HC=%u USB=%u KBD=%u",
    (UINT32)Hc, (UINT32)Count, (UINT32)Keys);
  DrawLine (11, Line, COLOR_HEADER);
  DEBUG ((DEBUG_ERROR, "[OTG9] %a\n", Line));
}
