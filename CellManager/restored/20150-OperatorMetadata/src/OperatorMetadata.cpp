/*++

Module Name:

    OperatorMetadata.cpp

Abstract:

    Starts the parser for the data of mobile operators.

    Windows can get a package for the operator of the SIM, with its name, icon, app and connection
    profiles. When the device setup manager has one, MbaeParserTask.exe reads it and writes what it
    finds to the accounts of the WWAN service. A scheduled task started it, "MNO Metadata Parser".
    20150 dropped the task and the parser. The parser of 19645 is beside this program, and this
    service does what the task did: same event, same account.

    From 20241 on the WWAN service does not give the SIM the ids any more that such a package is
    found by. So this is only for the builds before that.

Environment:

    User mode, ARM64. A service of its own, LocalSystem

--*/

#include <windows.h>
#include <winevt.h>
#include <string>

namespace
{
const WCHAR ServiceName[] = L"OperatorMetadata";
const WCHAR ParserName[] = L"MbaeParserTask.exe";

//
// The trigger of the task, unchanged
//
const WCHAR Query[] =
    L"<QueryList><Query Id='1'><Select Path='Microsoft-Windows-DeviceSetupManager/Operational'>"
    L"*[System/EventID=302] and *[EventData/Data[@Name='Prop_ServiceInfoNamespace']="
    L"'http://schemas.microsoft.com/windows/2010/12/DeviceMetadata/MobileBroadBandInfo']"
    L"</Select></Query></QueryList>";

SERVICE_STATUS_HANDLE g_status;
HANDLE g_stop;
HANDLE g_package; // there is a new one

void SetState(DWORD state, DWORD error = ERROR_SUCCESS)
{
    SERVICE_STATUS status = {SERVICE_WIN32_OWN_PROCESS, state};
    status.dwControlsAccepted = (state == SERVICE_RUNNING) ? (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN) : 0;
    status.dwWin32ExitCode = error;
    SetServiceStatus(g_status, &status);
}

DWORD WINAPI OnControl(DWORD control, DWORD, void *, void *)
{
    switch (control)
    {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
        SetState(SERVICE_STOP_PENDING);
        SetEvent(g_stop);
        return NO_ERROR;

    case SERVICE_CONTROL_INTERROGATE:
        return NO_ERROR;

    default:
        return ERROR_CALL_NOT_IMPLEMENTED;
    }
}

DWORD WINAPI OnPackage(EVT_SUBSCRIBE_NOTIFY_ACTION action, void *, EVT_HANDLE)
{
    if (action == EvtSubscribeActionDeliver)
    {
        SetEvent(g_package);
    }
    return ERROR_SUCCESS;
}

//
// The parser looks up the last events by itself, it takes no arguments.
//
HANDLE StartParser()
{
    WCHAR path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if ((length == 0) || (length == ARRAYSIZE(path)))
    {
        return nullptr;
    }
    std::wstring file(path);
    file.replace(file.rfind(L'\\') + 1, std::wstring::npos, ParserName);
    std::wstring command = L"\"" + file + L"\"";

    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION process;
    if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                        &process))
    {
        return nullptr;
    }
    CloseHandle(process.hThread);
    return process.hProcess;
}

//
// One parser at a time. What comes while it runs is for the next one.
//
void WaitForPackages()
{
    const HANDLE events[] = {g_stop, g_package};
    while (WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1)
    {
        const HANDLE parser = StartParser();
        if (parser != nullptr)
        {
            const HANDLE ends[] = {g_stop, parser};
            WaitForMultipleObjects(ARRAYSIZE(ends), ends, FALSE, INFINITE);
            CloseHandle(parser);
        }
    }
}

void WINAPI ServiceMain(DWORD, PWSTR *)
{
    g_status = RegisterServiceCtrlHandlerExW(ServiceName, OnControl, nullptr);
    if (g_status == nullptr)
    {
        return;
    }
    SetState(SERVICE_START_PENDING);

    DWORD error = ERROR_SUCCESS;
    EVT_HANDLE subscription = nullptr;
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_package = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if ((g_stop != nullptr) && (g_package != nullptr))
    {
        subscription =
            EvtSubscribe(nullptr, nullptr, nullptr, Query, nullptr, nullptr, OnPackage, EvtSubscribeToFutureEvents);
    }
    if (subscription == nullptr)
    {
        error = GetLastError();
    }
    else
    {
        SetState(SERVICE_RUNNING);
        WaitForPackages();
        EvtClose(subscription);
    }
    SetState(SERVICE_STOPPED, error);
}
}

int wmain()
{
    WCHAR name[ARRAYSIZE(ServiceName)];
    wcscpy_s(name, ServiceName);
    const SERVICE_TABLE_ENTRYW table[] = {{name, ServiceMain}, {nullptr, nullptr}};
    return StartServiceCtrlDispatcherW(table) ? 0 : GetLastError();
}
