// Zorn DWC3 xHCI capability registers. Only sample after HC binding.
// PP describes logical port power. It cannot measure connector voltage.
STATIC VOID
ProbePort (EFI_USB2_HC_PROTOCOL *Host, UINT8 P, UINTN Tick)
{
  volatile UINT32 *Base = (volatile UINT32 *)(UINTN)0x0A600000;
  UINT32 Cap, Len, Params, Count, Raw, Offset, Role;
  EFI_STATUS Status;
  CHAR8 Line[96];

  Cap = Base[0];
  Len = Cap & 0xff;
  Count = Base[1] >> 24;
  Params = Base[4];
  Role = (Base[0xC110 / 4] >> 12) & 3;
  if (Tick == 0 && P == 0) {
    DEBUG ((DEBUG_ERROR, "[OTG9] CAP=%08x ports=%u HCC=%08x role=%u CMD/STS below\n",
            Cap, Count, Params, Role));
  }
  if (Role != 1 || Len < 0x20 || Len > 0x80 || (Len & 3) ||
      Count == 0 || Count > 32 || P >= Count || Params == MAX_UINT32) {
    return;
  }
  if (Tick == 1 && P == 0) {
    EFI_USB_HC_STATE State = EfiUsbHcStateMaximum;
    UINT32 Cmd = Base[Len / 4];
    UINT32 Sts = Base[Len / 4 + 1];
    Status = Host->GetState (Host, &State);
    DEBUG ((DEBUG_ERROR, "[OTG9] GetState %r state=%u cmd=%x sts=%x\n",
            Status, (UINT32)State, Cmd, Sts));
    // Use the driver's own transition only on a clean, halted controller.
    if (!EFI_ERROR (Status) && State == EfiUsbHcStateHalt &&
        !(Cmd & (BIT0 | BIT1)) && (Sts & (BIT0 | BIT2 | BIT11 | BIT12)) == BIT0) {
      Status = Host->SetState (Host, EfiUsbHcStateOperational);
      DEBUG ((DEBUG_ERROR, "[OTG9] SetState Operational %r\n", Status));
      gBS->Stall (50000);
      State = EfiUsbHcStateMaximum;
      Status = Host->GetState (Host, &State);
    }
    AsciiSPrint (Line, sizeof (Line), "GetState %r state=%u cmd=%x sts=%x",
                 Status, (UINT32)State, Base[Len / 4], Base[Len / 4 + 1]);
    DrawLine (13, Line, COLOR_HEADER);
    DEBUG ((DEBUG_ERROR, "[OTG9] after %a\n", Line));
  }
  Offset = (Len + 0x400 + P * 16) / 4;
  Raw = Base[Offset];
  AsciiSPrint (Line, sizeof (Line), "P%u PORTSC=%08x PP=%u CCS=%u PLS=%u speed=%u",
               P+1, Raw, (Raw >> 9) & 1, Raw & 1, (Raw >> 5) & 15, (Raw >> 10) & 15);
  DrawLine (24 + P, Line, COLOR_HEADER);
  DEBUG ((DEBUG_ERROR, "[OTG9] t=%u %a cmd=%08x sts=%08x\n",
          (UINT32)Tick, Line, Base[Len / 4], Base[Len / 4 + 1]));
  if (Tick == 1 && (Params & BIT3) != 0 &&
      (Raw & (BIT9 | BIT3 | BIT0)) == 0) {
    Status = Host->SetRootHubPortFeature (Host, P, EfiUsbPortPower);
    DEBUG ((DEBUG_ERROR, "[OTG9] P%u SetPortPower=%r after=%08x\n",
            P+1, Status, Base[Offset]));
  }
}
