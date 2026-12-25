/*++

Module Name:

    phoneinfo.c

Abstract:

    What the MMS transport puts into its user agent, and the RIL service into its log.

    The desktop version of this file answers every question with an error, so messages were sent by
    an "Unknown device" of an "Unknown manufacturer". The names come from the firmware here.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>

#define PHONE_MANUFACTURER 0
#define PHONE_DEVICE 5

#define FIRMWARE_KEY L"HARDWARE\\DESCRIPTION\\System\\BIOS"

/*++

Routine Description:

    Version of Windows. The caller sets no size.

--*/

BOOL WINAPI
GetPhoneVersion(OSVERSIONINFOW *Version)
{
    if (Version == NULL)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Version->dwOSVersionInfoSize = sizeof(*Version);
#pragma warning(suppress : 4996)
    return GetVersionExW(Version);
}

HRESULT WINAPI
GetPhoneBuildString(WCHAR *Text,
                    DWORD Size)
{
    UNREFERENCED_PARAMETER(Text);
    UNREFERENCED_PARAMETER(Size);
    return E_NOTIMPL;
}

/*++

Routine Description:

    One text about the phone.

Arguments:

    Information - PHONE_MANUFACTURER or PHONE_DEVICE

    Buffer, Size - receive the text; Size counts characters

    Needed - receives the characters it takes, with the null

Return Value:

    FALSE for anything else, and if the firmware does not say. The caller has a text for that.

--*/

BOOL WINAPI
QueryPhoneInformation(DWORD Information,
                      WCHAR *Buffer,
                      SIZE_T Size,
                      SIZE_T *Needed)
{
    const WCHAR *Value;
    DWORD Bytes;
    LSTATUS Status;

    if (Information == PHONE_MANUFACTURER)
    {
        Value = L"SystemManufacturer";
    }
    else if (Information == PHONE_DEVICE)
    {
        Value = L"SystemProductName";
    }
    else
    {
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }

    if (Size > MAXDWORD / sizeof(WCHAR))
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    Bytes = Buffer != NULL ? (DWORD)(Size * sizeof(WCHAR)) : 0;
    Status =
        RegGetValueW(HKEY_LOCAL_MACHINE, FIRMWARE_KEY, Value, RRF_RT_REG_SZ, NULL, Buffer, &Bytes);
    if (Status != ERROR_SUCCESS)
    {
        SetLastError(Status);
        return FALSE;
    }

    if (Needed != NULL)
    {
        *Needed = Bytes / sizeof(WCHAR);
    }

    return TRUE;
}
