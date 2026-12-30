// The Basic Data marker follows the active radio, not a fixed GPT index.
// Nothing here changes a GPT entry or the contents of either firmware volume.
#include <Protocol/PartitionInfo.h>
#define ZORN_PIL_SLOTS 1

static EFI_GUID SlotInfo = EFI_PARTITION_INFO_PROTOCOL_GUID;
static EFI_GUID SlotBasic = {0xebd0a0a2,0xb9e5,0x4433,{0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7}};
// The board build must provide this installation's arch identity.
#ifndef MEOW_ARCH_GUID
#error Provide MEOW_ARCH_GUID, MEOW_ARCH_START and MEOW_ARCH_END in the local board configuration
#endif
static EFI_GUID SlotWin = MEOW_ARCH_GUID;
// These are two supported PIL type GUIDs, neither implies a slot suffix.
static EFI_GUID SlotTypes[] = {
  {0xbdb153ec,0xc7df,0x11ed,{0xaf,0xa1,0x02,0x42,0xac,0x12,0x00,0x02}},
  {0xa726ef56,0xc7df,0x11ed,{0xaf,0xa1,0x02,0x42,0xac,0x12,0x00,0x02}}
};
typedef struct {
  EFI_HANDLE Radio, Arch, Firmware;
  VOID *RadioFs, *FirmwareFs;
  EFI_GUID RadioId, FirmwareId;
  UINT64 RadioEnd;
  UINTN Count;
  CHAR16 Suffix;
  BOOLEAN Alternate;
} PIL_SLOT;
static PIL_SLOT SlotLive;

static EFI_PARTITION_ENTRY *SlotEntry(EFI_HANDLE H)
{
  EFI_PARTITION_INFO_PROTOCOL *P=NULL;
  if (!H || mOrigHandleProtocol(H,&SlotInfo,(VOID **)&P)!=EFI_SUCCESS ||
      !P || P->Type!=PARTITION_TYPE_GPT) return NULL;
  return &P->Info.Gpt;
}

static CHAR16 SlotName(EFI_PARTITION_ENTRY *G, CONST CHAR16 *Prefix, UINTN Len)
{
  if (CompareMem(G->PartitionName,Prefix,Len*sizeof(CHAR16)) ||
      G->PartitionName[Len+1]) return 0;
  CHAR16 C=G->PartitionName[Len];
  return C=='a' || C=='b' ? C : 0;
}

static BOOLEAN SlotBasicVolumes(PIL_SLOT *Out, BOOLEAN Single)
{
  EFI_HANDLE *L=NULL;
  ZeroMem(Out,sizeof(*Out));
  if (gBS->LocateHandleBuffer(ByProtocol,&SlotBasic,NULL,&Out->Count,&L)!=EFI_SUCCESS || !L)
    return FALSE;
  BOOLEAN Ok=Out->Count==(Single ? 1U : 2U);
  for (UINTN I=0;Ok && I<Out->Count;I++) {
    EFI_PARTITION_ENTRY *G=SlotEntry(L[I]);
    if (!G || !CompareGuid(&G->PartitionTypeGUID,&SlotBasic)) { Ok=FALSE; break; }
    CHAR16 S=SlotName(G,L"modem_",ARRAY_SIZE(L"modem_")-1);
    if (S && !Out->Radio && G->StartingLBA && G->EndingLBA>G->StartingLBA &&
        G->EndingLBA-G->StartingLBA==51711 && !IsZeroGuid(&G->UniquePartitionGUID) &&
        !CompareGuid(&G->UniquePartitionGUID,&SlotWin)) {
      Out->Radio=L[I]; Out->RadioId=G->UniquePartitionGUID;
      Out->Suffix=S; Out->RadioEnd=G->EndingLBA;
      Ok=mOrigHandleProtocol(L[I],&gEfiSimpleFileSystemProtocolGuid,&Out->RadioFs)==EFI_SUCCESS &&
         Out->RadioFs!=NULL;
    } else if (!Single && !Out->Arch && CompareGuid(&G->UniquePartitionGUID,&SlotWin) &&
               !CompareMem(G->PartitionName,L"arch",sizeof(L"arch")) &&
               G->StartingLBA==MEOW_ARCH_START && G->EndingLBA==MEOW_ARCH_END) {
      Out->Arch=L[I];
    } else Ok=FALSE;
  }
  gBS->FreePool(L);
  return Ok && Out->Radio && (Single || (Out->Arch && Out->Arch!=Out->Radio));
}

static BOOLEAN SlotMatches(CONST PIL_SLOT *Expected, BOOLEAN Single)
{
  PIL_SLOT Now;
  return Expected->Radio && SlotBasicVolumes(&Now,Single) &&
    Now.Radio==Expected->Radio && Now.RadioFs==Expected->RadioFs &&
    Now.Suffix==Expected->Suffix && Now.RadioEnd==Expected->RadioEnd &&
    CompareGuid(&Now.RadioId,&Expected->RadioId) && (Single || Now.Arch==Expected->Arch);
}

// Require one GPT name and exactly one marker on that same FS. The MPSS
// partition immediately follows its radio on both halves of the zorn layout.
static BOOLEAN SlotFirmware(PIL_SLOT *Route)
{
  EFI_HANDLE *L=NULL;
  UINTN N=0, Found=0;
  Route->Firmware=NULL;
  Route->FirmwareFs=NULL;
  if (!Route->Suffix ||
      gBS->LocateHandleBuffer(ByProtocol,&SlotInfo,NULL,&N,&L)!=EFI_SUCCESS || !L) return FALSE;
  for (UINTN I=0;I<N;I++) {
    EFI_PARTITION_ENTRY *G=SlotEntry(L[I]);
    if (!G || SlotName(G,L"modemfirmware_",ARRAY_SIZE(L"modemfirmware_")-1)!=Route->Suffix)
      continue;
    Found++;
    if (G->StartingLBA<=Route->RadioEnd || G->StartingLBA-Route->RadioEnd!=1 ||
        G->EndingLBA<=G->StartingLBA || G->EndingLBA-G->StartingLBA!=62975 ||
        IsZeroGuid(&G->UniquePartitionGUID) || CompareGuid(&G->UniquePartitionGUID,&Route->RadioId) ||
        CompareGuid(&G->UniquePartitionGUID,&SlotWin)) continue;
    Route->Alternate=CompareGuid(&G->PartitionTypeGUID,&SlotTypes[1]);
    if (!Route->Alternate && !CompareGuid(&G->PartitionTypeGUID,&SlotTypes[0])) continue;
    Route->Firmware=L[I];
    Route->FirmwareId=G->UniquePartitionGUID;
  }
  gBS->FreePool(L);
  if (Found!=1 || !Route->Firmware) return FALSE;
  EFI_GUID *Type=&SlotTypes[Route->Alternate];
  VOID *Marker=NULL;
  N=0; L=NULL;
  if (gBS->LocateHandleBuffer(ByProtocol,Type,NULL,&N,&L)!=EFI_SUCCESS || !L) return FALSE;
  BOOLEAN Ok=N==1 && L[0]==Route->Firmware &&
    mOrigHandleProtocol(L[0],Type,&Marker)==EFI_SUCCESS &&
    mOrigHandleProtocol(L[0],&gEfiSimpleFileSystemProtocolGuid,&Route->FirmwareFs)==EFI_SUCCESS &&
    Route->FirmwareFs && Route->FirmwareFs!=Route->RadioFs;
  gBS->FreePool(L);
  return Ok;
}

static BOOLEAN SlotSameFirmware(VOID)
{
  PIL_SLOT Now=SlotLive;
  return SlotMatches(&SlotLive,FALSE) && SlotFirmware(&Now) &&
    Now.Firmware==SlotLive.Firmware && Now.FirmwareFs==SlotLive.FirmwareFs &&
    Now.Alternate==SlotLive.Alternate && CompareGuid(&Now.FirmwareId,&SlotLive.FirmwareId);
}

static EFI_STATUS LoadZornAdsp(ZORN_PIL *Pil)
{
  PIL_SLOT Route;
  CHAR8 Msg[112];
  VOID *Marker=NULL, *Check=NULL;
  ZeroMem(&SlotLive,sizeof(SlotLive));
  BOOLEAN Pair=SlotBasicVolumes(&Route,FALSE);
  EFI_STATUS S=EFI_NOT_FOUND;
  if (Pair && Pil && Pil->Load) {
    S=mOrigHandleProtocol(Route.Arch,&SlotBasic,&Marker);
    if (S==EFI_SUCCESS) S=gBS->UninstallProtocolInterface(Route.Arch,&SlotBasic,Marker);
  }
  AsciiSPrint(Msg,sizeof(Msg),"ZP01 Basic=%u modem=%u slot=%c filter=%r",
              (UINT32)Route.Count,(UINT32)Pair,Route.Suffix ? Route.Suffix : '?',S);
  DrawLine(5,Msg,COLOR_HEADER);
  DEBUG((DEBUG_ERROR,"%a\n",Msg));
  if (S!=EFI_SUCCESS) return S;
  EFI_STATUS Result=SlotMatches(&Route,TRUE) ? Pil->Load(L"FULL_ADSP") : EFI_ABORTED;
  EFI_HANDLE Target=Route.Arch;
  S=gBS->InstallProtocolInterface(&Target,&SlotBasic,EFI_NATIVE_INTERFACE,Marker);
  BOOLEAN Restored=S==EFI_SUCCESS && Target==Route.Arch && SlotMatches(&Route,FALSE) &&
    mOrigHandleProtocol(Target,&SlotBasic,&Check)==EFI_SUCCESS && Check==Marker;
  DEBUG((DEBUG_ERROR,"ZP01 restore=%r verified=%u\n",S,(UINT32)Restored));
  if (!Restored) {
    DrawLine(5,"ZP01 marker restore failed",COLOR_HEADER);
    return EFI_ABORTED;
  }
  if (Result==EFI_SUCCESS) SlotLive=Route;
  return Result;
}
