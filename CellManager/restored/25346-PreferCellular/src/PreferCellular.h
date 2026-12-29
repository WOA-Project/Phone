/*++

Module Name:

    PreferCellular.h

Abstract:

    Prefer cellular over Wi-Fi.

    Up to 25300 the connection manager had a mode for this. It is missing from 25346 to 26100, and
    28020 has it again. In between, the connection manager still moves the traffic to cellular when
    the Wi-Fi is said to be bad, so that is what it is told as long as cellular is preferred. The rest
    is left to it: Ethernet goes first, no cellular when roaming or over the limit, and the Wi-Fi
    keeps the traffic when there is no cellular connection.

--*/

#pragma once

#include <windows.h>

//
// Parameter 0x12D of the connection manager (RouteManager::SetManualNetworkQuality)
//
const DWORD ManualNetworkQualityParameter = 0x12D;

enum ManualNetworkQuality : DWORD
{
    GoodQuality = 0,
    BadQuality = 1,
};

struct ManualNetworkQualityData
{
    DWORD Media; // WCM_MEDIA_TYPE
    WORD Family; // AF_INET or AF_INET6
    WORD Reserved;
    DWORD Quality;
};
static_assert(sizeof(ManualNetworkQualityData) == 12, "The connection manager takes 12 bytes");

struct __declspec(novtable) IConnectionManager
{
    virtual DWORD SetQuality(const ManualNetworkQualityData &data) = 0;
};

class PreferCellular
{
public:
    explicit PreferCellular(IConnectionManager &manager) : m_manager(manager)
    {
    }

    //
    // Tells the connection manager. It forgets what it was told with every new network interface, so
    // this is called again whenever one may have come; telling it twice changes nothing.
    //
    DWORD Apply(bool preferred);

    //
    // The Wi-Fi counts as good again, if it was made bad
    //
    void Withdraw();

private:
    DWORD Tell(ManualNetworkQuality quality);

    IConnectionManager &m_manager;
    bool m_told = false; // of anything, and it arrived
    bool m_bad = false;  // the Wi-Fi is, or may be, bad because of us
};
