#include <Protocol/Usb2HostController.h>
#include <Protocol/SimpleFileSystem.h>

STATIC CONST CHAR8 *LogStep;

STATIC EFI_STATUS
SaveHostLog (EFI_HANDLE Device)
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root, *File;
  UINTN Bytes;
  UINT8 *Buffer;
  EFI_STATUS S;

  LogStep = "image FS";
  if (Device == NULL) {
    return EFI_NOT_FOUND;
  }
  S = mOrigHandleProtocol (Device, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (S)) {
    return S;
  }
  LogStep = "volume";
  S = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (S)) {
    return S;
  }
  LogStep = "tag";
  S = Root->Open (Root, &File, L"\\ZORN.TAG", EFI_FILE_MODE_READ, 0);
  if (!EFI_ERROR (S)) {
    File->Close (File);
    LogStep = "buffer";
    S = gBS->AllocatePool (EfiBootServicesData, 65536, (VOID **)&Buffer);
    if (!EFI_ERROR (S)) {
      SetMem (Buffer, 65536, ' ');
      LogStep = "ring";
      S = EFI_NOT_READY;
      if (RingTail (Buffer, 65536) != 0) {
        LogStep = "create";
        S = Root->Open (Root, &File, L"\\OTG9.TXT",
                        EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
        if (!EFI_ERROR (S)) {
          LogStep = "write";
          Bytes = 65536;
          S = File->Write (File, &Bytes, Buffer);
          if (!EFI_ERROR (S)) {
            LogStep = "flush";
            S = Bytes == 65536 ? File->Flush (File) : EFI_VOLUME_FULL;
          }
          File->Close (File);
        }
      }
      gBS->FreePool (Buffer);
    }
  }
  Root->Close (Root);
  return S;
}

// PORT_PROBE
STATIC VOID
HostPorts (UINTN Tick)
{
  EFI_USB2_HC_PROTOCOL *Host;
  EFI_USB_PORT_STATUS Port;
  EFI_HANDLE *Handles;
  EFI_STATUS S;
  UINTN N, I;
  UINT8 Speed, Ports, Wide, P;
  CHAR8 Line[96];

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiUsb2HcProtocolGuid, NULL, &N, &Handles))) {
    return;
  }
  for (I = 0; I < N; I++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[I], &gEfiUsb2HcProtocolGuid, (VOID **)&Host)) ||
        EFI_ERROR (Host->GetCapability (Host, &Speed, &Ports, &Wide))) {
      continue;
    }
    if (Tick == 0) {
      S = gBS->ConnectController (Handles[I], NULL, NULL, TRUE);
      DEBUG ((DEBUG_ERROR, "[OTG9] bus connect %r ports=%u\n", S, Ports));
    }
    for (P = 0; P < Ports && P < 8; P++) {
      ProbePort (Host, P, Tick);
      ZeroMem (&Port, sizeof (Port));
      S = Host->GetRootHubPortStatus (Host, P, &Port);
      AsciiSPrint (Line, sizeof (Line), "P%u=%04x chg=%04x connected=%u low=%u power=%u %r",
        P+1, Port.PortStatus, Port.PortChangeStatus, Port.PortStatus & 1,
        (Port.PortStatus >> 9) & 1, (Port.PortStatus >> 8) & 1, S);
      DrawLine (14 + P, Line, COLOR_HEADER);
      DEBUG ((DEBUG_ERROR, "[OTG9] t=%u %a\n", (UINT32)Tick, Line));
    }
  }
  gBS->FreePool (Handles);
}
