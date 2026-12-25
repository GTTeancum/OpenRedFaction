/* The Xbox kernel calls the game program uses, provided by host_system.c. */
#ifndef RF_HOST_XBOXKRNL_H
#define RF_HOST_XBOXKRNL_H
#include <windows.h>
#include <stdint.h>
typedef LONG NTSTATUS;
typedef UCHAR KIRQL;
#define NT_SUCCESS(s) ((NTSTATUS)(s)>=0)
#define STATUS_SUCCESS ((NTSTATUS)0)
#ifndef STATUS_PENDING
#define STATUS_PENDING ((NTSTATUS)0x103)
#endif
#define STATUS_END_OF_FILE ((NTSTATUS)0xC0000011)
#ifndef STATUS_INVALID_PARAMETER
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xC000000D)
#endif
typedef struct _MM_STATISTICS {
    ULONG Length,TotalPhysicalPages,AvailablePages,VirtualMemoryBytesCommitted,VirtualMemoryBytesReserved,
        CachePagesCommitted,PoolPagesCommitted,StackPagesCommitted,ImagePagesCommitted;
} MM_STATISTICS;
NTSTATUS MmQueryStatistics(MM_STATISTICS *statistics);
PVOID MmAllocateContiguousMemoryEx(SIZE_T bytes,ULONG_PTR low,ULONG_PTR high,ULONG_PTR align,ULONG protect);
PVOID MmAllocateContiguousMemory(SIZE_T bytes);
void MmFreeContiguousMemory(PVOID memory);
SIZE_T MmQueryAllocationSize(PVOID memory);
/* Audio "interrupts" (XAudio2 callbacks) are excluded while raised. */
KIRQL KeRaiseIrqlToDpcLevel(void);
void KfLowerIrql(KIRQL irql);
void MmLockUnlockBufferPages(PVOID address,SIZE_T bytes,BOOLEAN unlock);
typedef struct {USHORT Length,MaximumLength;PSTR Buffer;} ANSI_STRING;
typedef struct {HANDLE RootDirectory;ANSI_STRING *ObjectName;ULONG Attributes;} OBJECT_ATTRIBUTES;
typedef struct {union {NTSTATUS Status;PVOID Pointer;};ULONG_PTR Information;} IO_STATUS_BLOCK;
#define OBJ_CASE_INSENSITIVE 0x40
#define ObDosDevicesDirectory() ((HANDLE)(LONG_PTR)-3)
#define InitializeObjectAttributes(p,n,a,r,s) do{(p)->RootDirectory=(r);(p)->ObjectName=(n);(p)->Attributes=(a);(void)(s);}while(0)
#define FILE_DIRECTORY_FILE 1
#define FILE_NO_INTERMEDIATE_BUFFERING 8
#define FILE_SYNCHRONOUS_IO_NONALERT 0x20
#define FILE_NON_DIRECTORY_FILE 0x40
#define FILE_RANDOM_ACCESS 0x800
#define FILE_OPEN 1
#define FILE_OPEN_IF 3
#define RtlInitAnsiString rf_host_RtlInitAnsiString
#define RtlNtStatusToDosError rf_host_RtlNtStatusToDosError
#define NtCreateFile rf_host_NtCreateFile
#define NtReadFile rf_host_NtReadFile
#define NtClose rf_host_NtClose
#define NtFlushBuffersFile rf_host_NtFlushBuffersFile
#define NtWaitForSingleObject rf_host_NtWaitForSingleObject
void RtlInitAnsiString(ANSI_STRING *string,PCSTR text);
ULONG RtlNtStatusToDosError(NTSTATUS status);
NTSTATUS NtCreateFile(HANDLE *file,ACCESS_MASK access,OBJECT_ATTRIBUTES *attributes,IO_STATUS_BLOCK *io,
    LARGE_INTEGER *size,ULONG flags,ULONG share,ULONG disposition,ULONG options);
NTSTATUS NtReadFile(HANDLE file,HANDLE event,PVOID apc,PVOID context,IO_STATUS_BLOCK *io,PVOID data,ULONG bytes,LARGE_INTEGER *at);
NTSTATUS NtClose(HANDLE file);
NTSTATUS NtFlushBuffersFile(HANDLE file,IO_STATUS_BLOCK *io);
#define FileEndOfFileInformation 20
#define NtSetInformationFile rf_host_NtSetInformationFile
typedef struct {LARGE_INTEGER EndOfFile;} FILE_END_OF_FILE_INFORMATION;
NTSTATUS NtSetInformationFile(HANDLE file,IO_STATUS_BLOCK *io,PVOID data,ULONG bytes,ULONG kind); /* length only */
NTSTATUS NtWaitForSingleObject(HANDLE file,BOOLEAN alertable,LARGE_INTEGER *timeout);
#endif
