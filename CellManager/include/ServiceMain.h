/*++

Module Name:

    ServiceMain.h

Abstract:

    The service that keeps CellManager running. In build 18908 this was a part
    of the WWAN AutoConfig service (WwanSvc).

--*/

#pragma once

class CServiceHandler
{
public:
    CServiceHandler();

    void Run(PCWSTR serviceName);

    static CServiceHandler s_ServiceInstance;

private:
    static DWORD WINAPI _ServiceControlHandler(DWORD control, DWORD eventType, void *eventData, void *context);
    static DWORD WINAPI _StopThreadProc(void *context);

    HRESULT Init(PCWSTR serviceName);
    HRESULT StartService();
    HRESULT StopService(bool running);
    void UpdateServiceStatus(DWORD state, DWORD exitCode, DWORD waitHint);
    HRESULT StartUpdateThread();
    HRESULT StopUpdateThread();

    SERVICE_STATUS_HANDLE m_statusHandle;
    SERVICE_STATUS m_status;
    DWORD m_checkPoint;
    HANDLE m_updateThread;
    HANDLE m_updateThreadStopEvent;
    HANDLE m_hTerminateEvent;
    HANDLE m_hCellManagerReadyToStopEvent;
    CO_MTA_USAGE_COOKIE m_mtaUsage;
    bool m_preshutdown;
    bool m_registered = false;
    bool m_telemetry = false;
    bool m_prepared = false;
    bool m_initialized = false;
    bool m_monitoring = false;
    LONG m_acceptStop = 0;
    LONG m_updateThreadSignalFailed = 0;
};

//
// RpcServer.cpp
//
ULONG RpcInitializeItem();
HRESULT RpcUninitializeItem();
bool RpcInterfaceActive() noexcept;

//
// IkeextMonitor.cpp
//
DWORD WwanStartMonitoringIkeext();
void WwanStopMonitoringIkeext();
