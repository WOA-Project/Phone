/*++

Module Name:

    ServiceMain.cpp

Abstract:

    Start and stop of the CellManager service, in the order and with the time
    limits WwanSvc 18908 had for this part of it.

--*/

#include "pch.h"
#include "CellService.h"
#include "ServiceMain.h"
#include "Telemetry.h"
#include "WwanEvents.h"
#include "WwanService.h"

namespace
{
const DWORD StatusWaitHint = 10000;
const DWORD StatusUpdateInterval = 5000;
const DWORD CellularShutdownTimeout = 20000;

bool IsHandleValid(HANDLE handle)
{
    return (handle != nullptr) && (handle != INVALID_HANDLE_VALUE);
}

//
// Makes one of the events of the service and reports a failure by its name.
//
HRESULT CreateServiceEvent(HANDLE *event, const char *name)
{
    HANDLE created = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (IsHandleValid(*event))
    {
        CloseHandle(*event);
    }
    *event = created;
    if (!IsHandleValid(created))
    {
        HRESULT hr = HResultFromLastError();
        EventWriteServiceMain_CreateEvent_Failed2(name, hr);
        return hr;
    }
    return S_OK;
}
}

CServiceHandler CServiceHandler::s_ServiceInstance;

CServiceHandler::CServiceHandler() :
    m_statusHandle(nullptr),
    m_status{},
    m_checkPoint(0),
    m_updateThread(nullptr),
    m_updateThreadStopEvent(nullptr),
    m_hTerminateEvent(nullptr),
    m_hCellManagerReadyToStopEvent(nullptr),
    m_mtaUsage(nullptr),
    m_preshutdown(false)
{
    m_status.dwServiceType = SERVICE_WIN32_SHARE_PROCESS;
}

HRESULT CServiceHandler::Init(PCWSTR serviceName)
{
    //
    // WwanSvc registered the provider later, in StartService. The events of
    // this function never reached anyone there.
    //
    m_statusHandle = RegisterServiceCtrlHandlerExW(serviceName, _ServiceControlHandler, this);
    if (m_statusHandle == nullptr)
    {
        EventWriteServiceMain_RegisterServiceCtrlHandlerEx_Failed();
        return E_UNEXPECTED;
    }

    HRESULT hr = CreateServiceEvent(&m_hTerminateEvent, "m_hTerminateEvent");
    if (SUCCEEDED(hr))
    {
        hr = CreateServiceEvent(&m_hCellManagerReadyToStopEvent, "m_hCellManagerReadyToStopEvent");
    }
    return hr;
}

HRESULT CServiceHandler::StartService()
{
    if (m_statusHandle == nullptr)
    {
        return E_UNEXPECTED;
    }

    UpdateServiceStatus(SERVICE_START_PENDING, NO_ERROR, StatusWaitHint);

    HRESULT hr = CoIncrementMTAUsage(&m_mtaUsage);
    if (FAILED(hr))
    {
        return hr;
    }

    EventRegisterMicrosoft_WindowsPhone_Net_Cellcore_CellManager();
    WwanEventsRegister();
    m_registered = true;
    HRESULT hrTelemetry = TraceLoggingRegister(g_hCellTelemetryProvider);
    m_telemetry = SUCCEEDED(hrTelemetry);
    if (FAILED(hrTelemetry))
    {
        EventWriteServiceMain_TraceLoggingRegister_Failed(hrTelemetry);
    }
    EventWriteServiceMain_ServiceStarting();
    hr = WwanServicePrepare();
    if (FAILED(hr))
    {
        return hr;
    }
    m_prepared = true;

    CellService *cellService = CellService::GetServiceInstance();
    if (cellService == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    cellService->Initialize(m_hCellManagerReadyToStopEvent);
    m_initialized = true;

    // The local interface auto-listens as soon as it is registered.
    const ULONG rpc = RpcInitializeItem();
    if (rpc != RPC_S_OK)
    {
        return HRESULT_FROM_WIN32(rpc);
    }

    //
    // Replaces the direct calls between the two halves of WwanSvc.
    //
    hr = WwanServiceConnect();
    if (FAILED(hr))
    {
        return hr;
    }

    hr = HRESULT_FROM_WIN32(WwanStartMonitoringIkeext());
    if (FAILED(hr))
    {
        return hr;
    }

    m_monitoring = true;
    InterlockedExchange(&m_acceptStop, 1);
    UpdateServiceStatus(SERVICE_RUNNING, NO_ERROR, 0);
    return S_OK;
}

HRESULT CServiceHandler::StopService(bool running)
{
    if (m_registered)
    {
        EventWriteServiceMain_ServiceStopping();
    }
    if (running)
    {
        // A missing progress reporter must not prevent the actual shutdown.
        StartUpdateThread();
        if (m_preshutdown)
        {
            CellService::s_Instance->SetPowerStateForAllModems(
                MODEM_POWER_SHUTING_DOWN, PowerStateChangeReason_UserChoice);
        }
        if (WaitForSingleObject(m_hCellManagerReadyToStopEvent, CellularShutdownTimeout) == WAIT_TIMEOUT)
        {
            EventWriteServiceMain_CellularShutdown_Timedout(CellularShutdownTimeout);
        }
    }

    if (m_monitoring)
    {
        WwanStopMonitoringIkeext();
        m_monitoring = false;
    }

    HRESULT hr = RpcUninitializeItem();
    if (FAILED(hr))
    {
        hr = RpcUninitializeItem();
    }

    // Never retire objects while an RPC thread might still call into them.
    // In this exceptional case retain ownership until this dedicated host exits.
    const bool active = RpcInterfaceActive();
    if (!active && m_prepared)
    {
        WwanServiceDisconnect();
        m_prepared = false;
    }
    if (!active && m_initialized)
    {
        CellService *service = CellService::s_Instance;
        service->Uninitialize();
        CellService::s_Instance = nullptr;
        service->Release();
        m_initialized = false;
    }

    if (m_updateThread != nullptr)
    {
        const HRESULT progress = StopUpdateThread();
        if (SUCCEEDED(hr))
        {
            hr = progress;
        }
    }
    if (active)
    {
        return FAILED(hr) ? hr : E_FAIL;
    }

    if (m_registered)
    {
        EventWriteServiceMain_ServiceStopped();
        if (m_telemetry)
        {
            TraceLoggingUnregister(g_hCellTelemetryProvider);
            m_telemetry = false;
        }
        WwanEventsUnregister();
        EventUnregisterMicrosoft_WindowsPhone_Net_Cellcore_CellManager();
        m_registered = false;
    }
    if (m_mtaUsage != nullptr)
    {
        CoDecrementMTAUsage(m_mtaUsage);
        m_mtaUsage = nullptr;
    }
    if (m_hCellManagerReadyToStopEvent)
    {
        CloseHandle(m_hCellManagerReadyToStopEvent);
        m_hCellManagerReadyToStopEvent = nullptr;
    }
    if (m_hTerminateEvent)
    {
        CloseHandle(m_hTerminateEvent);
        m_hTerminateEvent = nullptr;
    }
    return hr;
}

void CServiceHandler::Run(PCWSTR serviceName)
{
    if (RpcInterfaceActive())
    {
        // A failed previous drain prevents a second start in this host.
        return;
    }
    m_checkPoint = 1;
    m_preshutdown = false;
    HRESULT hr = Init(serviceName);
    if (!m_statusHandle)
    {
        return;
    }
    if (SUCCEEDED(hr))
    {
        hr = StartService();
    }

    // This service has no host-managed wait. Returning while it is running
    // releases the host reference to CellManager and its WWAPI worker code.
    const bool started = SUCCEEDED(hr);
    if (started && WaitForSingleObject(m_hTerminateEvent, INFINITE) != WAIT_OBJECT_0)
    {
        hr = HResultFromLastError();
        EventWriteServiceMain_WaitForSingleObject_Failed();
    }
    InterlockedExchange(&m_acceptStop, 0);
    const HRESULT stopped = StopService(started && SUCCEEDED(hr));
    if (SUCCEEDED(hr))
    {
        hr = stopped;
    }
    const DWORD error = SUCCEEDED(hr) ? NO_ERROR :
        (HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : static_cast<DWORD>(hr));
    UpdateServiceStatus(SERVICE_STOPPED, error, 0);
}

void CServiceHandler::UpdateServiceStatus(DWORD state, DWORD exitCode, DWORD waitHint)
{
    CELL_ASSERT(m_statusHandle != nullptr);

    m_status.dwCurrentState = state;
    m_status.dwWin32ExitCode = exitCode;
    m_status.dwControlsAccepted = (state == SERVICE_RUNNING) ?
        (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_POWEREVENT | SERVICE_ACCEPT_PRESHUTDOWN) : 0;
    m_status.dwWaitHint = waitHint;
    m_status.dwCheckPoint = ((state == SERVICE_STOPPED) || (state == SERVICE_RUNNING)) ? 0 : m_checkPoint++;
    SetServiceStatus(m_statusHandle, &m_status);
}

DWORD WINAPI CServiceHandler::_ServiceControlHandler(DWORD control, DWORD, void *, void *context)
{
    CServiceHandler *handler = static_cast<CServiceHandler *>(context);

    if ((control == SERVICE_CONTROL_PRESHUTDOWN || control == SERVICE_CONTROL_STOP) &&
        InterlockedExchange(&handler->m_acceptStop, 0))
    {
        handler->m_preshutdown = control == SERVICE_CONTROL_PRESHUTDOWN;
        handler->UpdateServiceStatus(SERVICE_STOP_PENDING, NO_ERROR, StatusWaitHint);
        if (!handler->m_preshutdown)
        {
            SetEvent(handler->m_hCellManagerReadyToStopEvent);
        }
        // Last use of the service events. The waiting thread now owns teardown.
        SetEvent(handler->m_hTerminateEvent);
    }
    return NO_ERROR;
}

//
// Advance the service control manager's checkpoint while shutdown is pending.
//
DWORD WINAPI CServiceHandler::_StopThreadProc(void *context)
{
    CServiceHandler *handler = static_cast<CServiceHandler *>(context);

    for (;;)
    {
        const DWORD result = WaitForSingleObject(handler->m_updateThreadStopEvent, StatusUpdateInterval);
        if (result == WAIT_OBJECT_0)
        {
            return NO_ERROR;
        }
        if (result != WAIT_TIMEOUT)
        {
            return ERROR_GEN_FAILURE;
        }

        if (InterlockedCompareExchange(&handler->m_updateThreadSignalFailed, 0, 0) != 0)
        {
            return NO_ERROR;
        }

        handler->UpdateServiceStatus(handler->m_status.dwCurrentState, NO_ERROR, StatusWaitHint);
    }
}

HRESULT CServiceHandler::StartUpdateThread()
{
    m_updateThreadStopEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_updateThreadStopEvent)
    {
        return HResultFromLastError();
    }

    InterlockedExchange(&m_updateThreadSignalFailed, 0);
    m_updateThread = CreateThread(nullptr, 0, _StopThreadProc, this, 0, nullptr);
    if (!m_updateThread)
    {
        const HRESULT hr = HResultFromLastError();
        CloseHandle(m_updateThreadStopEvent);
        m_updateThreadStopEvent = nullptr;
        return hr;
    }
    return S_OK;
}

HRESULT CServiceHandler::StopUpdateThread()
{
    CELL_ASSERT(IsHandleValid(m_updateThreadStopEvent));

    //
    // The thread must exit before we report SERVICE_STOPPED. If the event
    // cannot wake it, let it exit on its next checkpoint timeout.
    //
    HRESULT hr = S_OK;
    if (!SetEvent(m_updateThreadStopEvent))
    {
        hr = HResultFromLastError();
        InterlockedExchange(&m_updateThreadSignalFailed, 1);
    }

    if (WaitForSingleObject(m_updateThread, INFINITE) != WAIT_OBJECT_0)
    {
        __FatalError("servicemain.cpp", 533, "CServiceHandler::StopUpdateThread", GetLastError());
    }

    CloseHandle(m_updateThread);
    CloseHandle(m_updateThreadStopEvent);
    m_updateThread = nullptr;
    m_updateThreadStopEvent = nullptr;
    return hr;
}

extern "C" void WINAPI CellManagerSvcMain(DWORD argumentCount, PWSTR *arguments)
{
    CServiceHandler& handler = CServiceHandler::s_ServiceInstance;

    if (argumentCount == 0 || !arguments || !arguments[0])
    {
        EventWriteServiceMain_InvalidArg();
        return;
    }
    handler.Run(arguments[0]);
}

BOOL APIENTRY DllMain(HINSTANCE module, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
