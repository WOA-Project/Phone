/*++

Module Name:

    IkeextMonitor.cpp

Abstract:

    Tells CellManager when the IKE service starts or is removed: calls over
    Wi-Fi (IWLAN) need it.

--*/

#include "pch.h"
#include "CellService.h"
#include "ServiceMain.h"

namespace
{
PSC_NOTIFICATION_REGISTRATION g_notificationServiceIkeext;

VOID CALLBACK s_IkeextServiceStatusNotification(DWORD notify, PVOID)
{
    if ((notify == SERVICE_NOTIFY_RUNNING) || (notify == SERVICE_NOTIFY_STOPPED))
    {
        if (CellService *cellService = CellService::GetServiceInstance())
        {
            cellService->OnIkeextServiceStatusChanged(notify);
        }
    }
}
}

DWORD WwanStartMonitoringIkeext()
{
    DWORD error = NO_ERROR;
    PSC_NOTIFICATION_REGISTRATION registration = nullptr;
    SC_HANDLE service = nullptr;
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);

    if (manager != nullptr)
    {
        service = OpenServiceW(manager, L"Ikeext", SERVICE_QUERY_STATUS);
        if (service != nullptr)
        {
            error = SubscribeServiceChangeNotifications(
                service, SC_EVENT_STATUS_CHANGE, s_IkeextServiceStatusNotification, nullptr, &registration);
            if (error == NO_ERROR)
            {
                std::swap(registration, g_notificationServiceIkeext);
            }
        }
        else
        {
            error = GetLastError();
        }
    }
    else
    {
        error = GetLastError();
    }

    if (registration != nullptr)
    {
        UnsubscribeServiceChangeNotifications(registration);
    }
    if (service != nullptr)
    {
        CloseServiceHandle(service);
    }
    if (manager != nullptr)
    {
        CloseServiceHandle(manager);
    }
    return error;
}

void WwanStopMonitoringIkeext()
{
    if (g_notificationServiceIkeext != nullptr)
    {
        UnsubscribeServiceChangeNotifications(g_notificationServiceIkeext);
        g_notificationServiceIkeext = nullptr;
    }
}
