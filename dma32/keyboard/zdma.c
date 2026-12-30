// Zorn diagnostic. One directly connected low-speed boot keyboard on port 1.
#include <ntddk.h>
#define WDF_TYPE_DEFAULT_SECTION_NAME ".rdata"
#include <wdf.h>
#include <vhf.h>
typedef ULONG U;
typedef ULONGLONG Q;
typedef struct { U a,b,c,d; } TRB;
typedef struct { U off,idx,cycle; } RING;
typedef struct {
    PUCHAR io,mem;
    Q bus,pending;
    U op,db,ir,cs,slot,ep,ev,cycle,stage;
    RING cmd,ctl,in;
    WDFDMAENABLER dma;
    WDFCOMMONBUFFER buf;
    WDFTIMER timer;
    WDFKEY key;
    VHFHANDLE vhf;
    BOOLEAN running,ready;
    volatile LONG stopping;
} DEV;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEV,ctx)
DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD Add;
EVT_WDF_DEVICE_PREPARE_HARDWARE Prepare;
EVT_WDF_DEVICE_RELEASE_HARDWARE Release;
EVT_WDF_DEVICE_D0_ENTRY Enter;
EVT_WDF_DEVICE_D0_EXIT Leave;
EVT_WDF_TIMER Poll;
EVT_WDF_OBJECT_CONTEXT_CLEANUP Cleanup;
enum { DCBA=0, OUTCTX=4096, INPUT=8192, COMMAND=12288, EVENT=16384,
    CTRL=20480, INTIN=24576, ERST=28672, DATA=29696, REPORT=30720,
    PADLIST=31744, PAD=32768, SIZE=65536 };
static U rd(DEV *x,U n){return READ_REGISTER_ULONG((PULONG)(x->io+n));}
static void wr(DEV *x,U n,U v){WRITE_REGISTER_ULONG((PULONG)(x->io+n),v);}
static void ptr(DEV *x,U n,Q v){wr(x,n,(U)v); wr(x,n+4,(U)(v>>32));}
static void delay(U ms){LARGE_INTEGER t; t.QuadPart=-10000LL*ms; KeDelayExecutionThread(KernelMode,FALSE,&t);}
static void record(DEV *x,PCWSTR name,U v){
    UNICODE_STRING s;RtlInitUnicodeString(&s,name);
    if(x->key) WdfRegistryAssignULong(x->key,&s,v);
}
static void step(DEV *x,U v){x->stage=v; record(x,L"ZkeyStage",v);}
static BOOLEAN waitbit(DEV *x,U off,U mask,U want,U ms){
    do {if((rd(x,off)&mask)==want)return TRUE;delay(1);}while(--ms);
    record(x,L"ZkeyTimeout",off);record(x,L"ZkeyRegister",rd(x,off));return FALSE;
}
#define TYPE(n) ((U)(n)<<10)
static Q push(DEV *x,RING *r,Q addr,U len,U flags){
    volatile TRB *p=(volatile TRB*)(x->mem+r->off)+r->idx;
    Q loc=x->bus+r->off+r->idx*16;
    p->a=(U)addr;p->b=(U)(addr>>32);p->c=len;
    KeMemoryBarrier();p->d=flags|r->cycle;
    if(++r->idx==255){
        Q base=x->bus+r->off;
        ++p;p->a=(U)base;p->b=(U)(base>>32);p->c=0;
        KeMemoryBarrier();p->d=TYPE(6)|2|r->cycle;
        r->idx=0;r->cycle^=1;
    }
    KeMemoryBarrier();return loc;
}
static BOOLEAN event(DEV *x,TRB *out){
    volatile TRB *p=(volatile TRB*)(x->mem+EVENT)+x->ev;
    if((p->d&1)!=x->cycle)return FALSE;
    KeMemoryBarrier();*out=*p;
    if(++x->ev==256){x->ev=0;x->cycle^=1;}
    KeMemoryBarrier();ptr(x,x->ir+24,(x->bus+EVENT+x->ev*16)|8);
    return TRUE;
}
static BOOLEAN complete(DEV *x,U type,Q target,U *slot){
    for(U i=0;i<300;i++){
        TRB t;
        for(U n=0;n<64 && event(x,&t);n++){
            U kind=(t.d>>10)&63, cc=t.c>>24;
            if(kind==34)continue;
            if(kind!=type||cc!=1||(((Q)t.b<<32)|t.a)!=target){
                record(x,L"ZkeyEvent",t.d);record(x,L"ZkeyCompletion",cc);return FALSE;
            }
            if(slot)*slot=t.d>>24;
            return TRUE;
        }
        delay(1);
    }
    record(x,L"ZkeyTimeout",type);return FALSE;
}
static BOOLEAN command(DEV *x,U type,Q arg){
    Q loc=push(x,&x->cmd,arg,0,TYPE(type)|(x->slot<<24));
    wr(x,x->db,0);return complete(x,33,loc,type==9?&x->slot:NULL);
}
// Only standard IN descriptors and no-data SET requests.
static BOOLEAN control(DEV *x,U request,U value,U index,U len){
    Q setup=request|((Q)value<<16)|((Q)index<<32)|((Q)len<<48);
    if(len>1024)return FALSE;
    RtlZeroMemory(x->mem+DATA,1024);
    push(x,&x->ctl,setup,8,TYPE(2)|64|(len?3U<<16:0));
    if(len)push(x,&x->ctl,x->bus+DATA,len,TYPE(3)|(1U<<16));
    Q last=push(x,&x->ctl,0,0,TYPE(4)|32|(len?0:1U<<16));
    wr(x,x->db+4,1);return complete(x,32,last,NULL);
}
static void arm(DEV *x){
    x->pending=push(x,&x->in,x->bus+REPORT,8,TYPE(1)|32|4);
    wr(x,x->db+4,x->ep);
}
static BOOLEAN configure(DEV *x){
    U op=x->op,port=op+0x400;
    U params=rd(x,8),scratch=((params>>27)&31)|((params>>16)&0x3e0);
    U *ic=(U*)(x->mem+INPUT),*slot=ic+x->cs,*ep=slot+x->cs;
    PUCHAR d=x->mem+DATA;
    x->cmd=(RING){COMMAND,0,1};x->ctl=(RING){CTRL,0,1};x->in=(RING){INTIN,0,1};
    x->ev=x->slot=0;x->cycle=1;
    step(x,10);
    record(x,L"ZkeyInitialStatus",rd(x,op+4));
    record(x,L"ZkeyInitialPort",rd(x,port));
    record(x,L"ZkeyScratch",scratch);
    if(scratch>8 || !(rd(x,op+8)&1) || !(rd(x,op+4)&1))return FALSE;
    wr(x,op,2);
    if(!waitbit(x,op,2,0,500)||!waitbit(x,op+4,1<<11,0,500))return FALSE;
    RtlZeroMemory(x->mem,SIZE);
    if(scratch){
        *(Q*)x->mem=x->bus+PADLIST;
        for(U i=0;i<scratch;i++)((Q*)(x->mem+PADLIST))[i]=x->bus+PAD+4096*i;
    }
    ((Q*)x->mem)[1]=x->bus+OUTCTX;
    *(Q*)(x->mem+ERST)=x->bus+EVENT;
    *(U*)(x->mem+ERST+8)=256;
    KeMemoryBarrier();
    wr(x,op+0x38,1);ptr(x,op+0x30,x->bus);ptr(x,op+0x18,(x->bus+COMMAND)|1);
    wr(x,x->ir+8,1);ptr(x,x->ir+24,x->bus+EVENT);ptr(x,x->ir+16,x->bus+ERST);
    // Do not run DMA if the base registers failed to latch either half.
    if(rd(x,op+0x30)!=(U)x->bus || rd(x,op+0x34)!=(U)(x->bus>>32) ||
       rd(x,x->ir+16)!=(U)(x->bus+ERST) || rd(x,x->ir+20)!=(U)((x->bus+ERST)>>32)){
        record(x,L"ZkeyBadBase",1);
        return FALSE;
    }
    step(x,11);
    x->running=TRUE;wr(x,op,1);
    if(!waitbit(x,op+4,1,0,250))return FALSE;
    step(x,12);
    wr(x,port,1<<9);
    if(!waitbit(x,port,1,1,2000))return FALSE;
    record(x,L"ZkeyAttached",rd(x,port));
    delay(100);wr(x,port,(1<<9)|(1<<4));
    if(!waitbit(x,port,0x13,3,500))return FALSE;
    delay(20);
    U ps=rd(x,port);record(x,L"ZkeyPort",ps);
    if(((ps>>10)&15)!=2)return FALSE;
    wr(x,port,(1<<9)|(ps&0xfe0000));
    step(x,13);
    if(!command(x,9,0)||x->slot!=1)return FALSE;
    ic[1]=3;slot[0]=(1U<<27)|(2<<20);slot[1]=1<<16;
    ep[1]=(8<<16)|(4<<3)|6;*(Q*)(ep+2)=(x->bus+CTRL)|1;ep[4]=8;
    step(x,14);
    if(!command(x,11,x->bus+INPUT))return FALSE;
    delay(10);step(x,15);
    if(!control(x,0x680,0x100,0,18)||d[0]!=18||d[7]!=8)return FALSE;
    record(x,L"ZkeyVidPid",((U)d[9]<<24)|(d[8]<<16)|(d[11]<<8)|d[10]);
    step(x,16);
    if(!control(x,0x680,0x200,0,9))return FALSE;
    U len=d[2]+256*d[3];
    if(len<25||len>1024||!control(x,0x680,0x200,0,len))return FALSE;
    U iface=256,interval=0,config=d[5];
    for(U i=0;i+2<=len;){
        PUCHAR p=d+i;
        if(p[0]<2||p[0]>len-i)return FALSE;
        if(p[1]==4)iface=(p[0]>=9&&!p[3]&&p[5]==3&&p[6]==1&&p[7]==1)?p[2]:256;
        if(iface<256&&p[1]==5&&p[0]>=7&&(p[2]&0xf0)==0x80&&(p[2]&15)&&
           (p[3]&3)==3&&p[4]==8&&!p[5]&&p[6]){
            x->ep=2*(p[2]&15)+1;interval=p[6];break;
        }
        i+=p[0];
    }
    if(!interval||!config)return FALSE;
    record(x,L"ZkeyEndpoint",x->ep);
    RtlZeroMemory(ic,4096);
    ic[1]=1|(1U<<x->ep);
    RtlCopyMemory(slot,x->mem+OUTCTX,x->cs*4);
    slot[0]=(slot[0]&0x7ffffff)|(x->ep<<27);slot[3]=0;
    ep=slot+x->cs*x->ep;
    U exp=3;while(interval>>=1)exp++;
    ep[0]=exp<<16;ep[1]=(8<<16)|(7<<3)|6;
    *(Q*)(ep+2)=(x->bus+INTIN)|1;ep[4]=(8<<16)|8;
    step(x,17);
    if(!command(x,12,x->bus+INPUT))return FALSE;
    step(x,18);
    if(!control(x,9,config,0,0))return FALSE;
    step(x,19);
    if(!control(x,0xb21,0,iface,0))return FALSE;
    arm(x);step(x,20);return TRUE;
}
static UCHAR descriptor[]={
    0x05,1,0x09,6,0xa1,1,0x85,1,0x05,7,0x19,0xe0,0x29,0xe7,
    0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,
    0x95,6,0x75,8,0x15,0,0x25,0x65,0x05,7,0x19,0,0x29,0x65,0x81,0,0xc0
};
static NTSTATUS submit(DEV *x,BOOLEAN release){
    UCHAR data[9]={1};
    HID_XFER_PACKET report={data,sizeof(data),1};
    if(!release)RtlCopyMemory(data+1,x->mem+REPORT,8);
    return VhfReadReportSubmit(x->vhf,&report);
}
void Poll(WDFTIMER timer){
    DEV *x=ctx((WDFDEVICE)WdfTimerGetParentObject(timer));
    TRB t;
    if(!x->ready||x->stopping)return;
    if(!(rd(x,x->op+0x400)&1))goto stop;
    for(U n=0;n<32&&event(x,&t);n++){
        U kind=(t.d>>10)&63;
        if(kind==34)continue;
        if(kind!=32||t.c>>24!=1||(t.c&0xffffff)||((t.d>>16)&31)!=x->ep||t.d>>24!=1||
           (((Q)t.b<<32)|t.a)!=x->pending){
            record(x,L"ZkeyEvent",t.d);record(x,L"ZkeyCompletion",t.c>>24);goto stop;
        }
        NTSTATUS st=submit(x,FALSE);
        if(!NT_SUCCESS(st)){record(x,L"ZkeySubmitError",st);goto stop;}
        if(x->stage==20)step(x,22); // First report accepted by VHF. Never log report data.
        arm(x);
    }
    if(!x->stopping)WdfTimerStart(timer,WDF_REL_TIMEOUT_IN_MS(8));
    return;
stop:
    record(x,L"ZkeyStopPort",rd(x,x->op+0x400));
    step(x,21);
    x->ready=FALSE;
    submit(x,TRUE);
}
static void halt(DEV *x){
    if(x->running){
        wr(x,x->op,0);
        if(waitbit(x,x->op+4,1,1,500))x->running=FALSE;
    }
}
NTSTATUS Enter(WDFDEVICE dev,WDF_POWER_DEVICE_STATE old){
    DEV *x=ctx(dev);
    UNREFERENCED_PARAMETER(old);
    if(!configure(x)){
        record(x,L"ZkeyFailed",x->stage);
        halt(x);
        return STATUS_SUCCESS; // Leave diagnostic values available to the PE shell.
    }
    InterlockedExchange(&x->stopping,0);
    x->ready=TRUE;
    WdfTimerStart(x->timer,WDF_REL_TIMEOUT_IN_MS(10));
    return STATUS_SUCCESS;
}
NTSTATUS Leave(WDFDEVICE dev,WDF_POWER_DEVICE_STATE next){
    DEV *x=ctx(dev);
    UNREFERENCED_PARAMETER(next);
    InterlockedExchange(&x->stopping,1);
    WdfTimerStop(x->timer,TRUE);
    if(x->ready)submit(x,TRUE);
    x->ready=FALSE;halt(x);
    return x->running?STATUS_IO_TIMEOUT:STATUS_SUCCESS;
}
NTSTATUS Release(WDFDEVICE dev,WDFCMRESLIST list){
    DEV *x=ctx(dev);
    UNREFERENCED_PARAMETER(list);
    halt(x);
    if(x->running)return STATUS_IO_TIMEOUT;
    if(x->io){MmUnmapIoSpace(x->io,0xc100);x->io=NULL;}
    if(x->buf){WdfObjectDelete(x->buf);x->buf=NULL;}
    if(x->dma){WdfObjectDelete(x->dma);x->dma=NULL;}
    if(x->key){WdfRegistryClose(x->key);x->key=NULL;}
    return STATUS_SUCCESS;
}
NTSTATUS Prepare(WDFDEVICE dev,WDFCMRESLIST raw,WDFCMRESLIST translated){
    DEV *x=ctx(dev);
    UNREFERENCED_PARAMETER(raw);
    NTSTATUS st=WdfDeviceOpenRegistryKey(dev,PLUGPLAY_REGKEY_DEVICE,KEY_SET_VALUE,WDF_NO_OBJECT_ATTRIBUTES,&x->key);
    if(!NT_SUCCESS(st))return st;
    step(x,1);
    for(U i=0;i<WdfCmResourceListGetCount(translated);i++){
        PCM_PARTIAL_RESOURCE_DESCRIPTOR r=WdfCmResourceListGetDescriptor(translated,i);
        if(r&&r->Type==CmResourceTypeMemory&&r->u.Memory.Start.QuadPart==0xa600000&&r->u.Memory.Length==0xc100){
            x->io=MmMapIoSpaceEx(r->u.Memory.Start,0xc100,PAGE_READWRITE|PAGE_NOCACHE);break;
        }
    }
    if(!x->io)return STATUS_DEVICE_CONFIGURATION_ERROR;
    U cap=rd(x,0),hcc=rd(x,16);
    record(x,L"ZkeyCap",cap);
    if(cap!=0x01100020||hcc!=0x0110ffc5)return STATUS_DEVICE_CONFIGURATION_ERROR;
    x->op=32;x->cs=(hcc&4)?16:8;
    x->db=rd(x,20)&~3U;x->ir=(rd(x,24)&~31U)+32;
    if(x->db<0x500||x->db>0xc0f8||x->ir<0x520||x->ir>0xc0e0)return STATUS_DEVICE_CONFIGURATION_ERROR;
    WDF_DMA_ENABLER_CONFIG cfg;
    WDF_DMA_ENABLER_CONFIG_INIT(&cfg,WdfDmaProfileScatterGather,SIZE);
    record(x,L"ZdmaWidth",32);
    st=WdfDmaEnablerCreate(dev,&cfg,WDF_NO_OBJECT_ATTRIBUTES,&x->dma);
    record(x,L"ZdmaAdapterStatus",st);
    if(!NT_SUCCESS(st))return st;
    step(x,2);
    st=WdfCommonBufferCreate(x->dma,SIZE,WDF_NO_OBJECT_ATTRIBUTES,&x->buf);
    record(x,L"ZdmaBufferStatus",st);
    if(!NT_SUCCESS(st))return st;
    x->bus=WdfCommonBufferGetAlignedLogicalAddress(x->buf).QuadPart;
    x->mem=WdfCommonBufferGetAlignedVirtualAddress(x->buf);
    record(x,L"ZdmaLow",(U)x->bus);record(x,L"ZdmaHigh",(U)(x->bus>>32));
    step(x,3);
    if(!x->bus||(x->bus&4095)||x->bus>((1ULL<<32)-SIZE))return STATUS_DEVICE_CONFIGURATION_ERROR;
    return STATUS_SUCCESS;
}
void Cleanup(WDFOBJECT obj){
    DEV *x=ctx(obj);
    if(x->vhf){VhfDelete(x->vhf,TRUE);x->vhf=NULL;}
}
NTSTATUS Add(WDFDRIVER driver,PWDFDEVICE_INIT init){
    WDF_PNPPOWER_EVENT_CALLBACKS cb;
    WDFDEVICE dev;
    WDF_OBJECT_ATTRIBUTES a;
    WDF_TIMER_CONFIG tc;
    VHF_CONFIG vh;
    UNREFERENCED_PARAMETER(driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&cb);
    cb.EvtDevicePrepareHardware=Prepare;cb.EvtDeviceReleaseHardware=Release;
    cb.EvtDeviceD0Entry=Enter;cb.EvtDeviceD0Exit=Leave;
    WdfDeviceInitSetPnpPowerEventCallbacks(init,&cb);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a,DEV);
    a.ExecutionLevel=WdfExecutionLevelPassive;a.EvtCleanupCallback=Cleanup;
    NTSTATUS st=WdfDeviceCreate(&init,&a,&dev);
    if(!NT_SUCCESS(st))return st;
    DEV *x=ctx(dev);
    WdfDeviceSetAlignmentRequirement(dev,PAGE_SIZE-1);
    WDF_TIMER_CONFIG_INIT(&tc,Poll);
    tc.AutomaticSerialization=FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT(&a);a.ParentObject=dev;a.ExecutionLevel=WdfExecutionLevelPassive;
    st=WdfTimerCreate(&tc,&a,&x->timer);
    if(!NT_SUCCESS(st))return st;
    VHF_CONFIG_INIT(&vh,WdfDeviceWdmGetDeviceObject(dev),sizeof(descriptor),descriptor);
    WDFKEY diag=NULL;
    if(NT_SUCCESS(WdfDeviceOpenRegistryKey(dev,PLUGPLAY_REGKEY_DEVICE,KEY_SET_VALUE,WDF_NO_OBJECT_ATTRIBUTES,&diag)))
        x->key=diag;
    st=VhfCreate(&vh,&x->vhf);
    record(x,L"ZkeyVhfCreate",st);
    if(NT_SUCCESS(st)){
        st=VhfStart(x->vhf);
        record(x,L"ZkeyVhfStart",st);
    }
    if(diag){WdfRegistryClose(diag);x->key=NULL;}
    return st;
}
NTSTATUS DriverEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path){
    WDF_DRIVER_CONFIG cfg;
    HANDLE service;
    UNICODE_STRING marker;
    OBJECT_ATTRIBUTES attrs;
    ULONG reached=1;
    InitializeObjectAttributes(&attrs,path,OBJ_CASE_INSENSITIVE|OBJ_KERNEL_HANDLE,NULL,NULL);
    if(NT_SUCCESS(ZwOpenKey(&service,KEY_SET_VALUE,&attrs))){
        RtlInitUnicodeString(&marker,L"ZkeyEntry");
        ZwSetValueKey(service,&marker,0,REG_DWORD,&reached,sizeof(reached));
        ZwClose(service);
    }
    WDF_DRIVER_CONFIG_INIT(&cfg,Add);
    return WdfDriverCreate(driver,path,WDF_NO_OBJECT_ATTRIBUTES,&cfg,WDF_NO_HANDLE);
}
