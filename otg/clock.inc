// PM8550B eUSB2 host clock workaround from phy-qcom-eusb2-repeater.c.
// UsbConfigDxe 0xefcc uses SPMI WriteLong at +0x10. No VBUS writes.
typedef UINT32 (EFIAPI *ZORN_WRITE)(VOID *, UINT32, UINT32, UINT32, UINT32, UINT8 *, UINT32);

STATIC BOOLEAN
ClockByte (UINT8 *Table, UINT32 Reg, UINT8 Value)
{
  ZORN_READ ReadByte = *(ZORN_READ *)(Table + 8);
  ZORN_WRITE WriteByte = *(ZORN_WRITE *)(Table + 16);
  UINT8 Actual = 0xff;
  UINT32 Count = 0;
  UINT32 W, R;

  W = WriteByte (Table, 0, 7, 0, Reg, &Value, 1);
  R = ReadByte (Table, 0, 7, 0, Reg, &Actual, 1, &Count);
  DEBUG ((DEBUG_ERROR, "[OTG8] clock %x target=%x W=%x R=%x actual=%x n=%u\n",
          Reg, Value, W, R, Actual, Count));
  return W == 0 && R == 0 && Count == 1 && Actual == Value;
}

STATIC VOID
HostClock (UINT8 *Table, UINTN Tick, UINT8 *Snapshot)
{
  STATIC BOOLEAN Applied;
  // Only on the v7 baseline, in host mode, after the HC has started.
  volatile UINT32 *Base = (volatile UINT32 *)(UINTN)0x0A600000;
  if (Tick == 2 && !Applied && Snapshot[0] == 0x80 && Snapshot[1] == 0x80 &&
      Snapshot[3] == 0 && Snapshot[4] == 0 && *(ZORN_WRITE *)(Table + 16) != NULL &&
      Base[0] == 0x01100020 && ((Base[0xC110 / 4] >> 12) & 3) == 1 &&
      (Base[8] & BIT0) && !(Base[9] & BIT0)) {
    Applied = TRUE;
    if (ClockByte (Table, 0xfde8, BIT6) && ClockByte (Table, 0xfded, BIT6)) {
      return;
    }
  } else if (Tick != 11 || !Applied) {
    return;
  }
  // Restore baseline on failed write or when no interface enumerated.
  ClockByte (Table, 0xfde8, 0);
  ClockByte (Table, 0xfded, 0);
  Applied = FALSE;
}
