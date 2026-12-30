#include <ntddk.h>
DRIVER_INITIALIZE FxDriverEntry;
DRIVER_INITIALIZE ZornEntry;
static VOID Note(PCUNICODE_STRING path,PCWSTR name,ULONG value){
    HANDLE service;
    UNICODE_STRING marker;
    OBJECT_ATTRIBUTES attrs;
    InitializeObjectAttributes(&attrs,(PUNICODE_STRING)path,OBJ_CASE_INSENSITIVE|OBJ_KERNEL_HANDLE,NULL,NULL);
    if(NT_SUCCESS(ZwOpenKey(&service,KEY_SET_VALUE,&attrs))){
        RtlInitUnicodeString(&marker,name);
        ZwSetValueKey(service,&marker,0,REG_DWORD,&value,sizeof(value));
        ZwClose(service);
    }
}
NTSTATUS ZornEntry(PDRIVER_OBJECT driver,PUNICODE_STRING path){
    Note(path,L"ZkeyImage",1);
    NTSTATUS st=FxDriverEntry(driver,path);
    Note(path,L"ZkeyFramework",(ULONG)st);
    return st;
}
