/*++

Module Name:

    DataSync.cpp

Abstract:

    PhoneDataSync.dll of build 19041 keeps the call history, the speed dial and the message
    settings in the account of the user. Desktop Windows does not have it, and nothing starts it.
    It follows the two switches of the settings app by itself, but takes a missing one for on.
    Here both are off until the user says otherwise, and the DLL is not even loaded before.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "DataSync.h"
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
const wchar_t *const c_switches[] = {L"CallHistoryBackupEnabled", L"CallFavoritesBackupEnabled"};

/*++

Routine Description:

    Whether one of the switches is on. A missing one is written as off.

--*/

bool
IsWanted(HKEY key)
{
    bool wanted = false;
    for (const wchar_t *name : c_switches)
    {
        DWORD value = 0, size = sizeof(value);
        const LSTATUS status =
            RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
        if (status == ERROR_FILE_NOT_FOUND)
        {
            value = 0;
            RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value),
                           sizeof(value));
        }
        wanted |= !status && value;
    }
    return wanted;
}

void
Start()
{
    //
    // It works on threads of the thread pool, which have no apartment of their own.
    //
    CO_MTA_USAGE_COOKIE cookie;
    HMODULE module = LoadLibraryExW(L"PhoneDataSync.dll", nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    const auto initialize =
        module ? reinterpret_cast<HRESULT(WINAPI *)()>(
                     GetProcAddress(module, "InitializePhoneDataSync"))
               : nullptr;
    if (initialize && SUCCEEDED(CoIncrementMTAUsage(&cookie)))
    {
        initialize(); // begins after five minutes
    }
}

DWORD WINAPI
Watch(void *)
{
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Phone\\Settings", 0, nullptr, 0,
                        KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_NOTIFY, nullptr, &key, nullptr))
    {
        return 0;
    }
    HANDLE changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    //
    // The notification is asked for first, so no change gets lost in between. This also hears the
    // values written here, which is harmless.
    //
    while (changed && !RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE))
    {
        if (IsWanted(key))
        {
            Start();
            break;
        }
        WaitForSingleObject(changed, INFINITE);
    }
    if (changed)
    {
        CloseHandle(changed);
    }
    RegCloseKey(key);
    return 0;
}

} // namespace

void
WatchDataSync()
{
    if (HANDLE thread = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr))
    {
        CloseHandle(thread);
    }
}
