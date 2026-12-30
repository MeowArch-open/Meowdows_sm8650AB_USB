// zorn PILDxe installs this table at RVA 0x191b8. FULL_ADSP includes the DTB.
typedef EFI_STATUS (EFIAPI *ZORN_PIL_LOAD)(CONST CHAR16 *Name);
typedef struct {
  UINT64 Revision;
  ZORN_PIL_LOAD Load;
} ZORN_PIL;

#include "slots.inc"

STATIC VOID
ProbeAdsp (VOID)
{
  STATIC EFI_GUID Guid = {
    0x1f4f1da3, 0x4d8d, 0x4894, {0xba,0x2a,0x13,0xd3,0x20,0x7f,0x97,0x39}
  };
  ZORN_PIL *Pil = NULL;
  EFI_STATUS S;
  CHAR8 Line[96];

  S = gBS->LocateProtocol (&Guid, NULL, (VOID **)&Pil);
  DEBUG ((DEBUG_ERROR, "[ADP1] PIL locate %r rev=%lx\n", S, Pil ? Pil->Revision : 0ULL));
  if (!EFI_ERROR (S)) {
    S = EFI_UNSUPPORTED;
    if (Pil && Pil->Revision == 0x10005 && Pil->Load) {
      DrawLine (8, "ADP1 calling FULL_ADSP", COLOR_HEADER);
      S = LoadZornAdsp (Pil);
      gBS->Stall (3000000);
    }
  }
  AsciiSPrint (Line, sizeof (Line), "ADP1 PIL %r (0x%lx)", S, (UINT64)S);
  DrawLine (8, Line, COLOR_HEADER);
  DEBUG ((DEBUG_ERROR, "[ADP1] %a\n", Line));
}
