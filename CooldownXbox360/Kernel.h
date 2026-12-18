// Kernel.h : declarations of xboxkrnl exports and structures that the public
// XDK headers do not expose. All of them are exported by the SDK's xboxkrnl.lib.
#pragma once

typedef long NTSTATUS;

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

// Counted ANSI string used by the object manager (ObCreateSymbolicLink).
typedef struct _KSTRING
{
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} KSTRING, *PKSTRING;

// Counted UTF-16 string as laid out inside kernel structures.
typedef struct _KUNICODE_STRING
{
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} KUNICODE_STRING, *PKUNICODE_STRING;

// Loader entry returned (as a HANDLE) by XexGetModuleHandle.
typedef struct _LDR_DATA_TABLE_ENTRY
{
    LIST_ENTRY      InLoadOrderLinks;            // 0x00
    LIST_ENTRY      InClosureOrderLinks;         // 0x08
    LIST_ENTRY      InInitializationOrderLinks;  // 0x10
    PVOID           NtHeadersBase;               // 0x18
    PVOID           ImageBase;                   // 0x1C
    DWORD           SizeOfNtImage;               // 0x20
    KUNICODE_STRING FullDllName;                 // 0x24
    KUNICODE_STRING BaseDllName;                 // 0x2C
    DWORD           Flags;                       // 0x34
    DWORD           SizeOfFullImage;             // 0x38
    PVOID           EntryPoint;                  // 0x3C
    WORD            LoadCount;                   // 0x40
    WORD            ModuleIndex;                 // 0x42
    PVOID           DllBaseOriginal;             // 0x44
    DWORD           CheckSum;                    // 0x48
    DWORD           ModuleLoadFlags;             // 0x4C
    DWORD           TimeDateStamp;               // 0x50
    PVOID           LoadedImports;               // 0x54
    PVOID           XexHeaderBase;               // 0x58
} LDR_DATA_TABLE_ENTRY, *PLDR_DATA_TABLE_ENTRY;

// XEX optional header key of the import descriptor.
#define XEX_HEADER_IMPORTS 0x000103FF

typedef struct _XEX_IMPORT_DESCRIPTOR
{
    DWORD Size;
    DWORD NameTableSize;
    DWORD ModuleCount;
} XEX_IMPORT_DESCRIPTOR, *PXEX_IMPORT_DESCRIPTOR;

// One per imported module; followed by ImportCount record addresses.
typedef struct _XEX_IMPORT_TABLE
{
    DWORD TableSize;
    BYTE  NextImportDigest[0x14];
    DWORD ModuleNumber;
    DWORD Version[2];
    BYTE  Unused;
    BYTE  ModuleIndex;
    WORD  ImportCount;
} XEX_IMPORT_TABLE, *PXEX_IMPORT_TABLE;

// HalReturnToFirmware routines.
#define HAL_POWER_DOWN_ROUTINE 5

// ExCreateThread flag: thread belongs to the system process and survives title changes.
#define EX_CREATE_FLAG_SYSTEM 0x2

extern "C"
{
    VOID     HalSendSMCMessage(LPVOID pCommandBuffer, LPVOID pRecvBuffer);
    VOID     HalReturnToFirmware(DWORD dwPowerDownMode);
    NTSTATUS ObCreateSymbolicLink(PKSTRING SymbolicLinkName, PKSTRING DeviceName);
    DWORD    ExCreateThread(PHANDLE pHandle, DWORD dwStackSize, LPDWORD lpThreadId,
                            PVOID apiThreadStartup, LPTHREAD_START_ROUTINE lpStartAddress,
                            LPVOID lpParameter, DWORD dwCreationFlagsMod);
    VOID     XapiThreadStartup(VOID (__cdecl *StartRoutine)(VOID*), VOID* StartContext);
    NTSTATUS XexGetModuleHandle(PSZ moduleName, PHANDLE hand);
    NTSTATUS XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID* pvAddress);
    PVOID    RtlImageXexHeaderField(PVOID XexHeaderBase, DWORD ImageField);
}
