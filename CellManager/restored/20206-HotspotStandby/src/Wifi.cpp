/*++

Module Name:

    Wifi.cpp

Abstract:

    The Wi-Fi service, through its public functions.

Environment:

    User mode, ARM64

--*/

#include "Wifi.h"
#include <memory>

namespace
{
struct WlanDelete
{
    void operator()(void *memory) const
    {
        WlanFreeMemory(memory);
    }
};
template <typename T> using WlanPtr = std::unique_ptr<T, WlanDelete>;
}

Wifi::~Wifi()
{
    Close();
}

DWORD Wifi::Open(HANDLE changed)
{
    DWORD version;
    m_changed = changed;
    DWORD error = WlanOpenHandle(2, nullptr, &version, &m_client);
    if (error == ERROR_SUCCESS)
    {
        error = WlanRegisterNotification(m_client, WLAN_NOTIFICATION_SOURCE_ACM, TRUE, OnNotification, this, nullptr, nullptr);
    }
    if (error != ERROR_SUCCESS)
    {
        Close();
    }
    return error;
}

void Wifi::Close()
{
    if (m_client != nullptr)
    {
        WlanCloseHandle(m_client, nullptr);
        m_client = nullptr;
    }
}

void WINAPI Wifi::OnNotification(PWLAN_NOTIFICATION_DATA data, void *context)
{
    switch (data->NotificationCode)
    {
    case wlan_notification_acm_connection_complete:
    case wlan_notification_acm_disconnected:
    case wlan_notification_acm_scan_complete:
    case wlan_notification_acm_interface_arrival:
    case wlan_notification_acm_interface_removal:
        SetEvent(static_cast<Wifi *>(context)->m_changed);
        break;
    }
}

std::vector<WifiAdapter> Wifi::Adapters()
{
    std::vector<WifiAdapter> adapters;
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(m_client, nullptr, &list) != ERROR_SUCCESS)
    {
        return adapters;
    }
    const WlanPtr<WLAN_INTERFACE_INFO_LIST> owner(list);

    for (DWORD i = 0; i < list->dwNumberOfItems; i++)
    {
        WifiAdapter adapter = {list->InterfaceInfo[i].InterfaceGuid};
        adapter.connected = list->InterfaceInfo[i].isState == wlan_interface_state_connected;

        DWORD size;
        PVOID data = nullptr;
        if (adapter.connected && (WlanQueryInterface(m_client, &adapter.id, wlan_intf_opcode_current_connection, nullptr, &size,
                                                     &data, nullptr) == ERROR_SUCCESS))
        {
            const WlanPtr<WLAN_CONNECTION_ATTRIBUTES> connection(static_cast<PWLAN_CONNECTION_ATTRIBUTES>(data));
            adapter.profile = connection->strProfileName;
            adapter.hotspot = IsHotspot(adapter.id, connection->wlanAssociationAttributes.dot11Ssid);
        }
        adapters.push_back(std::move(adapter));
    }
    return adapters;
}

//
// As the original, any access point with the name of the network counts.
//
bool Wifi::IsHotspot(const GUID &adapter, const DOT11_SSID &network)
{
    PWLAN_BSS_LIST list = nullptr;
    if (WlanGetNetworkBssList(m_client, &adapter, nullptr, dot11_BSS_type_any, FALSE, nullptr, &list) != ERROR_SUCCESS)
    {
        return false;
    }
    const WlanPtr<WLAN_BSS_LIST> owner(list);

    for (DWORD i = 0; i < list->dwNumberOfItems; i++)
    {
        const WLAN_BSS_ENTRY &entry = list->wlanBssEntries[i];
        if ((entry.dot11Ssid.uSSIDLength == network.uSSIDLength) &&
            (memcmp(entry.dot11Ssid.ucSSID, network.ucSSID, network.uSSIDLength) == 0) &&
            IsPhoneHotspot(reinterpret_cast<const BYTE *>(&entry) + entry.ulIeOffset, entry.ulIeSize))
        {
            return true;
        }
    }
    return false;
}

bool Wifi::Disconnect(const GUID &adapter)
{
    return WlanDisconnect(m_client, &adapter, nullptr) == ERROR_SUCCESS;
}

bool Wifi::Connect(const GUID &adapter, const std::wstring &profile)
{
    WLAN_CONNECTION_PARAMETERS parameters = {wlan_connection_mode_profile, profile.c_str()};
    parameters.dot11BssType = dot11_BSS_type_any;
    return WlanConnect(m_client, &adapter, &parameters, nullptr) == ERROR_SUCCESS;
}

bool Wifi::IsInRange(const GUID &adapter, const std::wstring &profile)
{
    PWLAN_AVAILABLE_NETWORK_LIST list = nullptr;
    if (WlanGetAvailableNetworkList(m_client, &adapter, 0, nullptr, &list) != ERROR_SUCCESS)
    {
        return false;
    }
    const WlanPtr<WLAN_AVAILABLE_NETWORK_LIST> owner(list);

    for (DWORD i = 0; i < list->dwNumberOfItems; i++)
    {
        if (profile == list->Network[i].strProfileName)
        {
            return true;
        }
    }
    return false;
}

void Wifi::Scan(const GUID &adapter)
{
    WlanScan(m_client, &adapter, nullptr, nullptr, nullptr);
}
