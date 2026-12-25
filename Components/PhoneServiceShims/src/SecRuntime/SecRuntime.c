/*++

Module Name:

    SecRuntime.c

Abstract:

    The phone security functions its cellular services use.

    Three of them are thin wrappers around Windows API sets in the original too. The other two
    asked the phone's security manager, which desktop Windows does not have.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>

#define ACCESS_HELPER_API L"api-ms-win-security-accesshlpr-l1-1-0.dll"
#define CAPABILITY_API L"api-ms-win-security-capability-l1-1-0.dll"

typedef HRESULT(WINAPI *QUERY_DESCRIPTOR)(int ObjectType,
                                          const WCHAR *ObjectPath,
                                          void **SecurityDescriptor);
typedef void(WINAPI *FREE_DESCRIPTOR)(void *SecurityDescriptor);
typedef HRESULT(WINAPI *CAPABILITY_CHECK)(HANDLE Token,
                                          const WCHAR *Capability,
                                          BOOL *HasCapability);

static const WCHAR MmsTransport[] = L"MessagingMmsTransport.exe";

/*++

Routine Description:

    Looked up at run time, as in the original, so an older Windows without one API set still
    loads this DLL.

--*/

static FARPROC
FindApi(const WCHAR *Module,
        const char *Name)
{
    HMODULE Handle = LoadLibraryExW(Module, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);

    return Handle != NULL ? GetProcAddress(Handle, Name) : NULL;
}

HRESULT WINAPI
QueryTransientObjectSecurityDescriptor(int ObjectType,
                                       const WCHAR *ObjectPath,
                                       void **SecurityDescriptor)
{
    QUERY_DESCRIPTOR Query =
        (QUERY_DESCRIPTOR)FindApi(ACCESS_HELPER_API, "QueryTransientObjectSecurityDescriptor");

    if (Query == NULL)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    return Query(ObjectType, ObjectPath, SecurityDescriptor);
}

void WINAPI
FreeTransientObjectSecurityDescriptor(void *SecurityDescriptor)
{
    FREE_DESCRIPTOR Free =
        (FREE_DESCRIPTOR)FindApi(ACCESS_HELPER_API, "FreeTransientObjectSecurityDescriptor");

    if (Free != NULL)
    {
        Free(SecurityDescriptor);
    }
}

HRESULT WINAPI
CapabilityCheck(HANDLE Token,
                const WCHAR *Capability,
                BOOL *HasCapability)
{
    CAPABILITY_CHECK Check = (CAPABILITY_CHECK)FindApi(CAPABILITY_API, "CapabilityCheck");

    if (Check == NULL)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    return Check(Token, Capability, HasCapability);
}

/*++

Routine Description:

    Used to decide whether an application may intercept SMS. With no chambers to ask about,
    nobody may.

--*/

HRESULT WINAPI
CreateTokenFromChamberSid(const WCHAR *ChamberSid,
                          DWORD Flags,
                          HANDLE *Token)
{
    UNREFERENCED_PARAMETER(ChamberSid);
    UNREFERENCED_PARAMETER(Flags);

    if (Token == NULL)
    {
        return E_INVALIDARG;
    }

    *Token = NULL;
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}

/*++

Routine Description:

    The SMS service starts the MMS transport with this, from a folder that only exists on
    phones. Start the copy next to this DLL instead. It runs with the service's own rights: the
    phone ran it in a sandbox. Nothing else is started.

--*/

HRESULT WINAPI
CreateProcessInChamber(void *Reserved,
                       const WCHAR *ChamberId,
                       const WCHAR *Application,
                       WCHAR *CommandLine,
                       BOOL InheritHandles,
                       DWORD CreationFlags,
                       const WCHAR *CurrentDirectory,
                       STARTUPINFOW *StartupInfo,
                       PROCESS_INFORMATION *ProcessInformation)
{
    WCHAR Path[MAX_PATH];
    HMODULE Self;
    DWORD Length;
    DWORD Index;
    const WCHAR *Name;

    UNREFERENCED_PARAMETER(Reserved);
    UNREFERENCED_PARAMETER(ChamberId);

    if (Application == NULL || StartupInfo == NULL || ProcessInformation == NULL)
    {
        return E_INVALIDARG;
    }

    Name = Application;
    for (Index = 0; Application[Index] != L'\0'; Index++)
    {
        if (Application[Index] == L'\\')
        {
            Name = &Application[Index + 1];
        }
    }

    if (CompareStringOrdinal(Name, -1, MmsTransport, -1, TRUE) != CSTR_EQUAL)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    }

    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (const WCHAR *)CreateProcessInChamber, &Self))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    Length = GetModuleFileNameW(Self, Path, ARRAYSIZE(Path));
    if (Length == 0)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    while (Length != 0 && Path[Length - 1] != L'\\')
    {
        Length--;
    }

    //
    // GetModuleFileNameW cuts a long path short; the name may then not fit either.
    //
    if (Length + ARRAYSIZE(MmsTransport) > ARRAYSIZE(Path))
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    for (Index = 0; Index < ARRAYSIZE(MmsTransport); Index++)
    {
        Path[Length + Index] = MmsTransport[Index];
    }

    if (!CreateProcessW(Path, CommandLine, NULL, NULL, InheritHandles, CreationFlags, NULL,
                        CurrentDirectory, StartupInfo, ProcessInformation))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    return S_OK;
}
