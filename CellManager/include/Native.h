/*++

Module Name:

    Native.h

Abstract:

    System functions CellManager uses that the SDK does not declare: the state
    notifications (WNF) of ntdll, the security of named transient objects and
    the persistent registry paths of MobileNetworking.dll.

--*/

#pragma once

#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif
#ifndef STATUS_INVALID_PARAMETER_1
#define STATUS_INVALID_PARAMETER_1 ((NTSTATUS)0xC00000EFL)
#endif
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

typedef struct _WNF_STATE_NAME
{
    ULONG Data[2];
} WNF_STATE_NAME, *PWNF_STATE_NAME;

typedef const WNF_STATE_NAME *PCWNF_STATE_NAME;

typedef struct _WNF_TYPE_ID
{
    GUID TypeId;
} WNF_TYPE_ID, *PWNF_TYPE_ID;

typedef const WNF_TYPE_ID *PCWNF_TYPE_ID;

typedef ULONG WNF_CHANGE_STAMP, *PWNF_CHANGE_STAMP;

typedef enum _WNF_STATE_NAME_LIFETIME
{
    WnfWellKnownStateName,
    WnfPermanentStateName,
    WnfPersistentStateName,
    WnfTemporaryStateName
} WNF_STATE_NAME_LIFETIME;

typedef enum _WNF_DATA_SCOPE
{
    WnfDataScopeSystem,
    WnfDataScopeSession,
    WnfDataScopeUser,
    WnfDataScopeProcess,
    WnfDataScopeMachine
} WNF_DATA_SCOPE;

typedef NTSTATUS (NTAPI *PWNF_USER_CALLBACK)(
    WNF_STATE_NAME StateName,
    WNF_CHANGE_STAMP ChangeStamp,
    PWNF_TYPE_ID TypeId,
    PVOID CallbackContext,
    const VOID *Buffer,
    ULONG BufferSize);

inline bool operator==(const WNF_STATE_NAME& a, const WNF_STATE_NAME& b)
{
    return (a.Data[0] == b.Data[0]) && (a.Data[1] == b.Data[1]);
}

inline bool operator!=(const WNF_STATE_NAME& a, const WNF_STATE_NAME& b)
{
    return !(a == b);
}

extern "C"
{
//
// ntdll.dll
//
NTSYSAPI NTSTATUS NTAPI RtlPublishWnfStateData(
    WNF_STATE_NAME StateName,
    PCWNF_TYPE_ID TypeId,
    const VOID *Buffer,
    ULONG BufferSize,
    const VOID *ExplicitScope);

NTSYSAPI NTSTATUS NTAPI RtlQueryWnfStateData(
    PWNF_CHANGE_STAMP ChangeStamp,
    WNF_STATE_NAME StateName,
    PWNF_USER_CALLBACK Callback,
    PVOID CallbackContext,
    PWNF_TYPE_ID TypeId);

NTSYSAPI NTSTATUS NTAPI RtlSubscribeWnfStateChangeNotification(
    PVOID *Subscription,
    WNF_STATE_NAME StateName,
    WNF_CHANGE_STAMP ChangeStamp,
    PWNF_USER_CALLBACK Callback,
    PVOID CallbackContext,
    PCWNF_TYPE_ID TypeId,
    ULONG SerializationGroup,
    ULONG Flags);

NTSYSAPI NTSTATUS NTAPI RtlUnsubscribeWnfNotificationWithCompletionCallback(
    PVOID Subscription,
    VOID (NTAPI *CompletionCallback)(PVOID Context),
    PVOID CompletionContext);

NTSYSAPI ULONG NTAPI RtlAllocateWnfSerializationGroup(VOID);

NTSYSAPI NTSTATUS NTAPI NtCreateWnfStateName(
    PWNF_STATE_NAME StateName,
    WNF_STATE_NAME_LIFETIME NameLifetime,
    WNF_DATA_SCOPE DataScope,
    BOOLEAN PersistData,
    PCWNF_TYPE_ID TypeId,
    ULONG MaximumStateSize,
    PSECURITY_DESCRIPTOR SecurityDescriptor);

NTSYSAPI NTSTATUS NTAPI NtDeleteWnfStateName(PCWNF_STATE_NAME StateName);

NTSYSAPI ULONG NTAPI RtlNtStatusToDosError(NTSTATUS Status);

//
// api-ms-win-security-accesshlpr-l1-1-0.dll
//
typedef enum _TRANSIENT_OBJECT_TYPE
{
    TransientObjectAlpcPort = 8,
    TransientObjectRpc = 9,
    TransientObjectWnf = 10
} TRANSIENT_OBJECT_TYPE;

NTSTATUS NTAPI QueryTransientObjectSecurityDescriptor(
    TRANSIENT_OBJECT_TYPE ObjectType,
    PCWSTR ObjectName,
    PSECURITY_DESCRIPTOR *SecurityDescriptor);

VOID NTAPI FreeTransientObjectSecurityDescriptor(PSECURITY_DESCRIPTOR SecurityDescriptor);

//
// MobileNetworking.dll: registry paths that differ between editions. All of
// them return a Windows error code.
//
ULONG WINAPI GetPersistentRegPath(ULONG pathId, PCWSTR subKey, ULONG *length, PWSTR path);

ULONG WINAPI PersistentRegPathCreateKey(
    ULONG pathId, PCWSTR subKey, ULONG options, REGSAM access, SECURITY_ATTRIBUTES *security, HKEY *key, ULONG *disposition);

ULONG WINAPI PersistentRegPathOpenKey(ULONG pathId, PCWSTR subKey, ULONG options, REGSAM access, HKEY *key);

ULONG WINAPI PersistentRegPathGetValue(
    ULONG pathId, PCWSTR subKey, PCWSTR valueName, ULONG flags, ULONG *type, void *data, ULONG *dataSize);

ULONG WINAPI PersistentRegPathGetDWORD(ULONG pathId, PCWSTR subKey, PCWSTR valueName, ULONG *data);

ULONG WINAPI PersistentRegPathSetDWORD(ULONG pathId, PCWSTR subKey, PCWSTR valueName, ULONG data);
}

//
// GetPersistentRegPath with a buffer that grows. Returns a Windows error code.
//
ULONG GetPersistentRegPathWstring(ULONG pathId, PCWSTR subKey, std::wstring& path);
