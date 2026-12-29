/*++

Module Name:

    Wifi.h

Abstract:

    The Wi-Fi service, through its public functions.

Environment:

    User mode, ARM64

--*/

#pragma once

#include "HotspotStandby.h"
#include <wlanapi.h>

class Wifi : public IWifi
{
public:
    ~Wifi();

    //
    // Sets the event when a connection or the list of networks changes. The Wi-Fi service has to run.
    //
    DWORD Open(HANDLE changed);
    void Close();
    bool IsOpen() const
    {
        return m_client != nullptr;
    }

    std::vector<WifiAdapter> Adapters() override;
    bool Disconnect(const GUID &adapter) override;
    bool Connect(const GUID &adapter, const std::wstring &profile) override;
    bool IsInRange(const GUID &adapter, const std::wstring &profile) override;
    void Scan(const GUID &adapter) override;

private:
    static void WINAPI OnNotification(PWLAN_NOTIFICATION_DATA data, void *context);
    bool IsHotspot(const GUID &adapter, const DOT11_SSID &network);

    HANDLE m_client = nullptr;
    HANDLE m_changed = nullptr;
};
