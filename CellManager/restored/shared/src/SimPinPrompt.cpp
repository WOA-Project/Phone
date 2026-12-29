/*++

Module Name:

    SimPinPrompt.cpp

Abstract:

    Asks for the PIN of the SIM when someone wants to call while it is locked:
    _RequestWwanSimOperationPrompt of the phone service of 23595.

    The request goes to the WWAN service, as before. That one started the app for the PIN until
    22000. Since 22463 it sends the request on to the modem, with no PIN in it, where Cell Manager
    takes it and starts the app. A modem that Cell Manager does not have would really try the empty
    PIN, so it is not asked.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallProgress.h"

namespace
{
const WCHAR AdaptersKey[] = L"SYSTEM\\CurrentControlSet\\Services\\CellManager\\PhoneAdapters";

const DWORD OpcodeSimPin = 0;
const DWORD OpcodeInterfaceObject = 7;

//
// The object of 22463 to 29712
//
const DWORD InterfaceObjectSize = 2280;
const DWORD PinTypeOffset = 2024;
const DWORD PinTypeNone = 0;

struct PinAction
{
    DWORD PinType;
    DWORD PinOperation; // 0: enter
    WCHAR Pin[17];
    WCHAR NewPin[17];
    BYTE LaunchApp;
};
static_assert(sizeof(PinAction) == 80, "PinAction");

typedef DWORD(WINAPI *OpenHandleFunction)(DWORD, void *, DWORD *, HANDLE *);
typedef DWORD(WINAPI *CloseHandleFunction)(HANDLE, void *);
typedef DWORD(WINAPI *QueryInterfaceFunction)(HANDLE, const GUID *, DWORD, void *, DWORD *, void **, void *, void *);
typedef DWORD(WINAPI *SetInterfaceFunction)(HANDLE, const GUID *, DWORD, DWORD, const void *, DWORD *, void *,
                                            void *);
typedef void(WINAPI *FreeMemoryFunction)(void *);

struct WwanFunctions
{
    OpenHandleFunction Open;
    CloseHandleFunction Close;
    QueryInterfaceFunction Query;
    SetInterfaceFunction Set;
    FreeMemoryFunction Free;
};

template <class T>
bool Find(HMODULE module, PCSTR name, T& function)
{
    function = reinterpret_cast<T>(reinterpret_cast<void *>(GetProcAddress(module, name)));
    return function != nullptr;
}

bool LoadWwan(WwanFunctions& wwan)
{
    const HMODULE module = LoadLibraryExW(L"wwapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return (module != nullptr) && Find(module, "WwanOpenHandle", wwan.Open) &&
           Find(module, "WwanCloseHandle", wwan.Close) && Find(module, "WwanQueryInterface", wwan.Query) &&
           Find(module, "WwanSetInterface", wwan.Set) && Find(module, "WwanFreeMemory", wwan.Free);
}

HRESULT AskModem(const WwanFunctions& wwan, HANDLE client, const GUID& adapter)
{
    DWORD size = 0;
    void *object = nullptr;
    DWORD error = wwan.Query(client, &adapter, OpcodeInterfaceObject, nullptr, &size, &object, nullptr, nullptr);
    if (error != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(error);
    }
    PinAction action = {};
    if ((object != nullptr) && (size == InterfaceObjectSize))
    {
        action.PinType = *reinterpret_cast<const DWORD *>(static_cast<const BYTE *>(object) + PinTypeOffset);
    }
    wwan.Free(object);
    if (action.PinType == PinTypeNone)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }

    DWORD request = 0;
    action.LaunchApp = 1;
    error = wwan.Set(client, &adapter, OpcodeSimPin, sizeof(action), &action, &request, nullptr, nullptr);
    return HRESULT_FROM_WIN32(error);
}
}

HRESULT RequestSimPinPrompt()
{
    HKEY adapters;
    LSTATUS status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, AdaptersKey, 0, KEY_ENUMERATE_SUB_KEYS, &adapters);
    if (status != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(status);
    }

    static WwanFunctions wwan;
    static const bool loaded = LoadWwan(wwan);
    HRESULT hr = loaded ? HRESULT_FROM_WIN32(ERROR_NOT_FOUND) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    DWORD version = 0;
    HANDLE client = nullptr;
    if (loaded)
    {
        const DWORD error = wwan.Open(1, nullptr, &version, &client);
        if (error != ERROR_SUCCESS)
        {
            RegCloseKey(adapters);
            return HRESULT_FROM_WIN32(error);
        }
    }

    WCHAR name[64];
    for (DWORD i = 0; loaded && FAILED(hr); i++)
    {
        DWORD length = ARRAYSIZE(name);
        if (RegEnumKeyExW(adapters, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
        {
            break;
        }
        GUID adapter;
        if (SUCCEEDED(CLSIDFromString(name, &adapter)))
        {
            hr = AskModem(wwan, client, adapter);
        }
    }
    if (loaded)
    {
        wwan.Close(client, nullptr);
    }
    RegCloseKey(adapters);
    return hr;
}

HRESULT (*g_requestSimPinPrompt)() = RequestSimPinPrompt;
