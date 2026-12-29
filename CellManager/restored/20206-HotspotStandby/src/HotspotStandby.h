/*++

Module Name:

    HotspotStandby.h

Abstract:

    Leaves the hotspot of a phone when the PC has been in standby for a while.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <string>
#include <vector>

//
// One Wi-Fi adapter and what it is connected to
//
struct WifiAdapter
{
    GUID id;
    bool connected;
    bool hotspot;         // connected to the hotspot of a phone
    std::wstring profile; // the profile of the connection
};

//
// The Wi-Fi service. The tests have one of their own.
//
struct __declspec(novtable) IWifi
{
    virtual std::vector<WifiAdapter> Adapters() = 0;
    virtual bool Disconnect(const GUID &adapter) = 0;
    virtual bool Connect(const GUID &adapter, const std::wstring &profile) = 0;
    virtual bool IsInRange(const GUID &adapter, const std::wstring &profile) = 0;
    virtual void Scan(const GUID &adapter) = 0;
};

//
// Whether the information elements of an access point carry the tethering identifier of a phone
//
bool IsPhoneHotspot(const BYTE *elements, size_t size);

class HotspotStandby
{
public:
    explicit HotspotStandby(IWifi &wifi) : m_wifi(wifi)
    {
    }

    void EnterStandby(DWORD timeout, ULONGLONG now);
    void ExitStandby(ULONGLONG now);

    //
    // Something changed, or the time is up
    //
    void Evaluate(ULONGLONG now);

    //
    // Milliseconds until Evaluate has to run again
    //
    DWORD Wait(ULONGLONG now) const;

private:
    struct Left
    {
        GUID adapter;
        std::wstring profile;
        int attempts;
    };

    void Block(const WifiAdapter &adapter);
    void Rejoin(const std::vector<WifiAdapter> &adapters);

    IWifi &m_wifi;
    bool m_standby = false;
    bool m_timeUp = false;
    DWORD m_timeout = 0;
    ULONGLONG m_deadline = 0; // 0: the timer does not run
    std::vector<Left> m_left; // hotspots to join again after standby
};
