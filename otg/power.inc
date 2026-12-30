// Zorn-specific protocol calls, pinned to the driver builds below.
// UsbPwrCtrl table 0x80e8: GetVbusDetect, GetVbusSourceOK, GetTypeCPortStatus.
// UsbConfigDxe 0xf074: SPMI read on bus 0, SID 7 (PM8550B).
typedef EFI_STATUS (EFIAPI *ZORN_QUERY)(UINT32, VOID *);
typedef UINT32 (EFIAPI *ZORN_READ)(VOID *, UINT32, UINT32, UINT32, UINT32, UINT8 *, UINT32, UINT32 *);

// GetHwInfo (UsbPwrCtrlDxe 0x42ac) returns port count and a pointer
// to the first byte after the count. Copy unaligned port selectors.
typedef struct {
  UINT32 Count;
  UINT8 *Ports;
} ZORN_HW_INFO;
typedef EFI_STATUS (EFIAPI *ZORN_HW_QUERY)(ZORN_HW_INFO *);

STATIC VOID
LogPowerRoutes (UINT8 *Table)
{
  ZORN_HW_INFO Info = { 0, NULL };
  ZORN_HW_QUERY GetInfo = *(ZORN_HW_QUERY *)(Table + 8);
  UINT32 Routes[2];
  UINTN I;
  STATIC CONST UINT8 Fields[] = { 0x30, 0x50, 0x70, 0x80 };

  if (GetInfo == NULL || EFI_ERROR (GetInfo (&Info)) || Info.Count == 0 ||
      Info.Count > 8 || Info.Ports == NULL) {
    DEBUG ((DEBUG_ERROR, "[OTG9] no power route info\n"));
    return;
  }
  DEBUG ((DEBUG_ERROR, "[OTG9] ports=%u id=%u\n", Info.Count, Info.Ports[0]));
  for (I = 0; I < ARRAY_SIZE (Fields); I++) {
    CopyMem (Routes, Info.Ports + Fields[I] - 1, sizeof (Routes));
    DEBUG ((DEBUG_ERROR, "[OTG9] route+%x primary=%u fallback=%u\n",
            Fields[I], Routes[0], Routes[1]));
  }
}

STATIC VOID
SamplePower (UINTN Tick)
{
  STATIC EFI_GUID PowerGuid = {
    0xe07df17e, 0xe79e, 0x4150, {0x93,0x78,0x50,0x62,0x3a,0x14,0x99,0x4a}
  };
  STATIC EFI_GUID SpmiGuid = {
    0xfa5f306b, 0xf47d, 0x4ac4, {0xa4,0x7d,0x88,0x2f,0x82,0x04,0xec,0x30}
  };
  STATIC CONST UINT8 Slots[] = { 0x10, 0x18, 0x30 };
  STATIC CONST UINT8 Regs[] = { 0x08, 0x46, 0x51, 0xe8, 0xed };
  UINT8 *Table;
  UINT32 Values[64], ReadCount, Result;
  UINT8 Byte;
  UINTN I;
  EFI_STATUS S;
  ZORN_QUERY Query;
  ZORN_READ ReadByte;

  S = gBS->LocateProtocol (&PowerGuid, NULL, (VOID **)&Table);
  DEBUG ((DEBUG_ERROR, "[OTG9] t=%u power=%r\n", (UINT32)Tick, S));
  if (!EFI_ERROR (S) && Table != NULL && *(UINT32 *)Table == 0x10003) {
    if (Tick == 0) {
      LogPowerRoutes (Table);
    }
    for (I = 0; I < ARRAY_SIZE (Slots); I++) {
      Query = *(ZORN_QUERY *)(Table + Slots[I]);
      if (Query != NULL) {
        SetMem (Values, sizeof (Values), 0xa5);
        S = Query (0, Values);
        DEBUG ((DEBUG_ERROR, "[OTG9] power+%x %r data=%08x %08x %08x %08x\n",
                Slots[I], S, Values[0], Values[1], Values[2], Values[3]));
      }
    }
  }
  S = gBS->LocateProtocol (&SpmiGuid, NULL, (VOID **)&Table);
  DEBUG ((DEBUG_ERROR, "[OTG9] spmi=%r\n", S));
  if (EFI_ERROR (S) || Table == NULL) {
    return;
  }
  ReadByte = *(ZORN_READ *)(Table + 8);
  if (ReadByte == NULL) {
    return;
  }
  for (I = 0; I < ARRAY_SIZE (Regs); I++) {
    Byte = 0;
    ReadCount = 0;
    Result = ReadByte (Table, 0, 7, 0, 0xfd00 + Regs[I], &Byte, 1, &ReadCount);
    DEBUG ((DEBUG_ERROR, "[OTG9] FD%02x=%02x rc=%x count=%u\n",
            Regs[I], Byte, Result, ReadCount));
  }
}
