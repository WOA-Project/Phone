/*++

Module Name:

    MmsDeviceInfo.c

Abstract:

    What the MMS transport of 19041 puts into its user agent.

    It asks the API set ext-ms-windowscore-deviceinfo-l1-1-0, which Windows still knows but has
    nothing behind, and then the loader does not look for a file. The driver package has a copy of
    the transport that asks for this file instead. The names come from the firmware here.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>

#define DEVICE_MANUFACTURER 1
#define DEVICE_MODEL 3

#define FIRMWARE_KEY L"HARDWARE\\DESCRIPTION\\System\\BIOS"

/*++

Routine Description:

    One text about the phone.

Arguments:

    Information - DEVICE_MANUFACTURER or DEVICE_MODEL

    Buffer, Size - receive the text; Size counts characters

    Needed - receives the characters it takes, with the null

Return Value:

    A Win32 error. ERROR_INSUFFICIENT_BUFFER comes with the size.

--*/

DWORD WINAPI
QueryDeviceInformation(DWORD Information,
                       WCHAR *Buffer,
                       SIZE_T Size,
                       SIZE_T *Needed)
{
    const WCHAR *Value;
    DWORD Bytes;
    LSTATUS Status;

    if (Information == DEVICE_MANUFACTURER)
    {
        Value = L"SystemManufacturer";
    }
    else if (Information == DEVICE_MODEL)
    {
        Value = L"SystemProductName";
    }
    else
    {
        return ERROR_NOT_SUPPORTED;
    }

    if (Size > MAXDWORD / sizeof(WCHAR))
    {
        return ERROR_INVALID_PARAMETER;
    }

    Bytes = Buffer != NULL ? (DWORD)(Size * sizeof(WCHAR)) : 0;
    Status =
        RegGetValueW(HKEY_LOCAL_MACHINE, FIRMWARE_KEY, Value, RRF_RT_REG_SZ, NULL, Buffer, &Bytes);
    if (Status != ERROR_SUCCESS && Status != ERROR_MORE_DATA)
    {
        return Status;
    }

    if (Needed != NULL)
    {
        *Needed = Bytes / sizeof(WCHAR);
    }

    return Buffer != NULL && Status == ERROR_SUCCESS ? ERROR_SUCCESS : ERROR_INSUFFICIENT_BUFFER;
}
