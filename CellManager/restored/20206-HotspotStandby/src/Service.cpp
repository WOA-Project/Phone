/*++

Module Name:

    Service.cpp

Abstract:

    The service. It follows standby and the Wi-Fi connections, HotspotStandby.cpp decides.

    The connection manager heard of standby as a client of the power dependency coordinator. It
    still is one, and there is one place for it, so this service reads the events of the kernel.

Environment:

    User mode, ARM64. A service of its own, LocalSystem

--*/

#include "Wifi.h"
#include <atomic>
#include <winevt.h>

namespace
{
const WCHAR ServiceName[] = L"HotspotStandby";

const DWORD EnteringStandby = 506;
const WCHAR Query[] = L"<QueryList><Query Id='1'><Select Path='System'>*[System[Provider[@Name='Microsoft-Windows-Kernel-Power']"
                      L" and (EventID=506 or EventID=507)]]</Select></Query></QueryList>";

const DWORD DefaultTimeout = 600000; // the original's
const DWORD RetryOpen = 60000;

SERVICE_STATUS_HANDLE g_status;
HANDLE g_stop;
HANDLE g_power;   // standby began or ended
HANDLE g_changed; // a connection changed
std::atomic<bool> g_standby;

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

DWORD WINAPI OnPower(EVT_SUBSCRIBE_NOTIFY_ACTION action, void *context, EVT_HANDLE event)
{
    if (action != EvtSubscribeActionDeliver)
    {
        return ERROR_SUCCESS;
    }

    alignas(EVT_VARIANT) BYTE buffer[4096];
    DWORD used;
    DWORD count;
    if (EvtRender(static_cast<EVT_HANDLE>(context), event, EvtRenderEventValues, sizeof(buffer), buffer, &used, &count) &&
        (count > EvtSystemEventID))
    {
        g_standby = reinterpret_cast<const EVT_VARIANT *>(buffer)[EvtSystemEventID].UInt16Val == EnteringStandby;
        SetEvent(g_power);
    }
    return ERROR_SUCCESS;
}

//
// Not there or 0: ten minutes
//
DWORD GetTimeout()
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    if ((RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\WcmSvc", L"dwTetheringTearDownTimeoutInCS", RRF_RT_REG_DWORD,
                      nullptr, &value, &size) != ERROR_SUCCESS) ||
        (value == 0))
    {
        return DefaultTimeout;
    }
    return value;
}

void Run()
{
    Wifi wifi;
    HotspotStandby hotspots(wifi);
    bool standby = false;

    const HANDLE events[] = {g_stop, g_power, g_changed};
    for (;;)
    {
        //
        // The Wi-Fi service may start later than this one
        //
        const DWORD wait = wifi.IsOpen() || (wifi.Open(g_changed) == ERROR_SUCCESS) ? hotspots.Wait(GetTickCount64()) : RetryOpen;
        if (WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, wait) == WAIT_OBJECT_0)
        {
            return;
        }
        if (!wifi.IsOpen())
        {
            continue;
        }

        const ULONGLONG now = GetTickCount64();
        if (g_standby != standby)
        {
            standby = !standby;
            if (standby)
            {
                hotspots.EnterStandby(GetTimeout(), now);
            }
            else
            {
                hotspots.ExitStandby(now);
            }
        }
        else
        {
            hotspots.Evaluate(now);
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
    g_power = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const EVT_HANDLE render = EvtCreateRenderContext(0, nullptr, EvtRenderContextSystem);
    if ((g_stop != nullptr) && (g_power != nullptr) && (g_changed != nullptr) && (render != nullptr))
    {
        subscription = EvtSubscribe(nullptr, nullptr, nullptr, Query, nullptr, render, OnPower, EvtSubscribeToFutureEvents);
    }
    if (subscription == nullptr)
    {
        error = GetLastError();
    }
    else
    {
        SetState(SERVICE_RUNNING);
        Run();
        EvtClose(subscription);
    }
    if (render != nullptr)
    {
        EvtClose(render);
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
