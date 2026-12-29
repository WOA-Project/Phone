/*++

Module Name:

    QuietHoursOfUser.cpp

Abstract:

    Whether do not disturb is on, for a process that runs as the user. The phone service has
    QuietHoursAccess.cpp for this.

Environment:

    User mode, ARM64. Runs inside the user data service

--*/

#include "MessageProvider.h"
#include "QuietHours.h"

//
// AssistantMode::CreateTelephonyQuietHoursSettingsInstance
//
HRESULT OpenQuietHoursObject(REFCLSID classId, REFIID iid, void **object)
{
    return CoCreateInstance(classId, nullptr, CLSCTX_ALL, iid, object);
}

//
// For calls that are repeated, there are none here.
//
bool IsSameCaller(PCWSTR, PCWSTR)
{
    return false;
}

//
// If nobody knows, the message is like any other.
//
bool IsQuietForMessages()
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Contacts\\Settings", L"AssistantModeOverride",
                     RRF_RT_DWORD, nullptr, &value, &size) == ERROR_SUCCESS)
    {
        return value == 1;
    }
    BOOL allowed = TRUE;
    const HRESULT hr =
        AskQuietHours([&allowed](TelephonyQuietHours *object) { return object->ShouldAllowAllMessages(&allowed); });
    return SUCCEEDED(hr) && !allowed;
}
