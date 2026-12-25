/*++

Module Name:

    MmsLauncher.c

Abstract:

    Starts the MMS transport.

    Windows and the SMS service both start MessagingMmsTransport.exe in System32. That file is gone,
    so the driver package puts this one there. It starts the real one, which is next to the DLL of
    the SMS service.

Environment:

    User mode, ARM64. Built without the C runtime

--*/

#include <windows.h>

#define SERVICE_KEY L"SYSTEM\\CurrentControlSet\\Services\\MessagingSMSTransport\\Parameters"

void WINAPI
Start(void)
{
    static const WCHAR Name[] = L"MessagingMmsTransport.exe";
    static WCHAR Path[MAX_PATH + ARRAYSIZE(Name)];
    static STARTUPINFOW Startup;
    static PROCESS_INFORMATION Process;
    DWORD Bytes = MAX_PATH * sizeof(WCHAR);
    DWORD Length;
    DWORD Index;
    LSTATUS Status;

    Status = RegGetValueW(HKEY_LOCAL_MACHINE, SERVICE_KEY, L"ServiceDll", RRF_RT_REG_SZ, NULL, Path,
                          &Bytes);
    if (Status != ERROR_SUCCESS)
    {
        ExitProcess(Status);
    }

    Length = lstrlenW(Path);
    while (Length != 0 && Path[Length - 1] != L'\\')
    {
        Length--;
    }

    for (Index = 0; Index < ARRAYSIZE(Name); Index++)
    {
        ((volatile WCHAR *)Path)[Length + Index] = Name[Index];
    }

    //
    // Nobody passes arguments, and the caller does not wait. The exit code is for testing.
    //
    Startup.cb = sizeof(Startup);
    if (Length == 0 ||
        !CreateProcessW(Path, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &Startup, &Process))
    {
        ExitProcess(Length == 0 ? ERROR_BAD_PATHNAME : GetLastError());
    }

    CloseHandle(Process.hThread);
    CloseHandle(Process.hProcess);
    ExitProcess(ERROR_SUCCESS);
}
