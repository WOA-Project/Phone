/*++

Module Name:

    Service.cpp

Abstract:

    The service. It follows the setting and the network interfaces, PreferCellular.cpp does the rest.

Environment:

    User mode, ARM64. A service of its own, LocalSystem

--*/

#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include "Manager.h"
#include "Suggestion.h"

namespace
{
const WCHAR ServiceName[] = L"PreferCellular";

//
// The setting has the place and name that 28020 gives it, so it still counts after an upgrade
//
const WCHAR PoliciesKey[] = L"Software\\Policies\\Microsoft\\Windows";
const WCHAR SettingKey[] = L"Software\\Policies\\Microsoft\\Windows\\WcmSvc\\GroupPolicy";
const WCHAR SettingName[] = L"PreferCellularOverWiFi";

//
// What the user chose on the settings page: "Always" was AllowFailover = 2 until 25163. Later versions write the same number for
// something else, so the settings app adds a second value to it. Every user may write here, as before.
//
const WCHAR ChoiceKey[] = L"SOFTWARE\\Microsoft\\WcmSvc\\CellularFailover";
const WCHAR FailoverName[] = L"AllowFailover";
const WCHAR ChoiceName[] = L"PreferCellular";
const DWORD FailoverAlways = 2;

const DWORD Settle = 2000;      // interfaces come with a burst of changes
const DWORD Again = 15000;      // the connection manager may hear of a new interface later than we do
const DWORD Refresh = 300000;   // it may have been restarted
const DWORD RetryFailed = 30000;

const DWORD AcceptedControls = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_SESSIONCHANGE;

SERVICE_STATUS_HANDLE g_status;
HANDLE g_stop;
HANDLE g_interfaces; // changed
HANDLE g_policies;   // changed
HANDLE g_choice;     // changed

void SetState(DWORD state, DWORD error = ERROR_SUCCESS)
{
    SERVICE_STATUS status = {SERVICE_WIN32_OWN_PROCESS, state};
    status.dwControlsAccepted = (state == SERVICE_RUNNING) ? AcceptedControls : 0;
    status.dwWin32ExitCode = error;
    SetServiceStatus(g_status, &status);
}

DWORD WINAPI OnControl(DWORD control, DWORD type, void *, void *)
{
    switch (control)
    {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
        SetState(SERVICE_STOP_PENDING);
        SetEvent(g_stop);
        return NO_ERROR;

    case SERVICE_CONTROL_SESSIONCHANGE:
        if (type == WTS_SESSION_LOGON)
        {
            SetEvent(g_interfaces); // the suggestion waits for a user
        }
        return NO_ERROR;

    case SERVICE_CONTROL_INTERROGATE:
        return NO_ERROR;

    default:
        return ERROR_CALL_NOT_IMPLEMENTED;
    }
}

void WINAPI OnInterface(void *, MIB_IPINTERFACE_ROW *, MIB_NOTIFICATION_TYPE)
{
    SetEvent(g_interfaces);
}

bool HasNumber(PCWSTR key, PCWSTR name, DWORD expected)
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    return (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS) &&
           (value == expected);
}

bool IsPreferred()
{
    return HasNumber(SettingKey, SettingName, 1) ||
           (HasNumber(ChoiceKey, FailoverName, FailoverAlways) && HasNumber(ChoiceKey, ChoiceName, 1));
}

void Watch(HKEY key, HANDLE event)
{
    if (key != nullptr)
    {
        RegNotifyChangeKeyValue(key, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC,
                                event, TRUE);
    }
}

void Run()
{
    ConnectionManager manager;
    PreferCellular cellular(manager);
    SuggestionSystem suggestions(g_stop);

    HKEY policies = nullptr;
    RegOpenKeyExW(HKEY_LOCAL_MACHINE, PoliciesKey, 0, KEY_NOTIFY, &policies);
    Watch(policies, g_policies);
    HKEY choice = nullptr;
    RegOpenKeyExW(HKEY_LOCAL_MACHINE, ChoiceKey, 0, KEY_NOTIFY, &choice);
    Watch(choice, g_choice);

    const HANDLE events[] = {g_stop, g_interfaces, g_policies, g_choice};
    DWORD wait = 0;
    bool again = true;
    bool look = true;
    for (;;)
    {
        const DWORD result = WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, wait);
        if (result == WAIT_OBJECT_0)
        {
            break;
        }
        if (result == WAIT_OBJECT_0 + 1)
        {
            wait = Settle;
            again = true;
            look = true;
            continue;
        }
        if (result == WAIT_OBJECT_0 + 2)
        {
            Watch(policies, g_policies);
        }
        if (result == WAIT_OBJECT_0 + 3)
        {
            Watch(choice, g_choice);
        }

        const bool preferred = IsPreferred();
        if (cellular.Apply(preferred) != ERROR_SUCCESS)
        {
            wait = RetryFailed;
        }
        else if (!preferred)
        {
            wait = INFINITE;
        }
        else
        {
            wait = again ? Again : Refresh;
            again = false;
        }

        if (look)
        {
            look = false;
            LookAtConnections(suggestions, HKEY_LOCAL_MACHINE, preferred);
        }
    }

    cellular.Withdraw();
    if (policies != nullptr)
    {
        RegCloseKey(policies);
    }
    if (choice != nullptr)
    {
        RegCloseKey(choice);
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

    //
    // Nothing to bring back when Windows has it
    //
    if (ConnectionManager::KnowsPreferCellular())
    {
        SetState(SERVICE_STOPPED);
        return;
    }

    DWORD error = ERROR_SUCCESS;
    HANDLE notification = nullptr;
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_interfaces = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_policies = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_choice = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if ((g_stop == nullptr) || (g_interfaces == nullptr) || (g_policies == nullptr))
    {
        error = GetLastError();
    }
    else
    {
        error = NotifyIpInterfaceChange(AF_UNSPEC, OnInterface, nullptr, FALSE, &notification);
    }
    if (error == ERROR_SUCCESS)
    {
        SetState(SERVICE_RUNNING);
        Run();
        CancelMibChangeNotify2(notification);
    }
    SetState(SERVICE_STOPPED, error);
}
}

int wmain(int count, PWSTR *arguments)
{
    if ((count == 4) && (wcscmp(arguments[1], SuggestSwitch) == 0))
    {
        return SuggestAsUser(arguments[2], arguments[3]);
    }

    WCHAR name[ARRAYSIZE(ServiceName)];
    wcscpy_s(name, ServiceName);
    const SERVICE_TABLE_ENTRYW table[] = {{name, ServiceMain}, {nullptr, nullptr}};
    return StartServiceCtrlDispatcherW(table) ? 0 : GetLastError();
}
