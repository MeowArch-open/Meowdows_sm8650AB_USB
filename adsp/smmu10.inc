// Read-only SM8650 SMMU-v2 snapshot. Never dereference a translation table.
STATIC VOID
UsbSmmuSnapshot (UINT32 Phase)
{
  volatile UINT32 *G = (volatile UINT32 *)(UINTN)0x15000000;
  UINT32 Id0, Id1, Cr, I, Smr, S2, Mask, Bank, Matches = 0;
  BOOLEAN Ext;
  DrawLine (5, Phase ? "AD10 SMMU after Host" : "AD10 SMMU before PIL", COLOR_HEADER);
  Id0 = G[8];
  Id1 = G[9];
  Cr = G[0];
  DEBUG ((DEBUG_ERROR, "[AD10] phase=%u ID0=%08x ID1=%08x CR0=%08x\n", Phase, Id0, Id1, Cr));
  if (Id0 == MAX_UINT32 || Id1 == MAX_UINT32 || Cr == MAX_UINT32 || !(Id0 & 255)) {
    return;
  }
  Ext = (Id0 & BIT8) && (Cr & BIT3);
  for (I = 0; I < (Id0 & 255); ++I) {
    Smr = G[0x800/4 + I];
    Mask = (Smr >> 16) & (Ext ? 0xffff : 0x7fff);
    if (((Smr ^ 0x40) & ~Mask & (Ext ? 0xffff : 0x7fff)) != 0) {
      continue;
    }
    S2 = G[0xc00/4 + I];
    if (!(Ext ? (S2 & BIT10) : (Smr & BIT31))) {
      continue;
    }
    Matches++;
    Bank = S2 & 255;
    DEBUG ((DEBUG_ERROR, "[AD10] phase=%u SID40 slot=%u SMR=%08x S2CR=%08x CB=%u\n", Phase, I, Smr, S2, Bank));
    // 1 MiB aperture, 4 KiB pages, 128 pages per half. Only inspect USB's active bank.
    if (!(S2 & 0x30000) && Bank < (Id1 & 255) && Bank < 128 && (Id1 >> 28) == 6) {
      volatile UINT32 *Cb = G + (0x80000 + Bank * 4096)/4;
      DEBUG ((DEBUG_ERROR, "[AD10] phase=%u SCTLR=%08x TTBR0=%08x:%08x TCR=%08x FSR=%08x\n",
              Phase, Cb[0], Cb[9], Cb[8], Cb[0x30/4], Cb[0x58/4]));
    }
  }
  DEBUG ((DEBUG_ERROR, "[AD10] phase=%u SID40 matches=%u\n", Phase, Matches));
}
