/*++

Module Name:

    HotspotStandby.cpp

Abstract:

    Leaves the hotspot of a phone when the PC has been in standby for a while.

    The connection manager (wcmsvc.dll) did this until 20170: CdeEnterConnectedStandby,
    ApplyTetheringTearDownPolicyFilter, TetheringTeardownTimerCallback and
    CdeExitConnectedStandby. After ten minutes in standby it took every hotspot of a phone out of
    the networks that may be used, so that the phone could switch its hotspot off, and let them in
    again when standby ended. wcmcsp.dll recognized the hotspots.

    From outside, a network is taken out by disconnecting it. It is not joined again by itself then,
    so this code does it when standby is over.

Environment:

    User mode, ARM64

--*/

#include "HotspotStandby.h"
#include <algorithm>

namespace
{
const BYTE VendorElement = 0xDD;
const BYTE MicrosoftOui[] = {0x00, 0x50, 0xF2};
const BYTE TetheringType = 0x12;
const WORD TetheringIdentifier = 0x2B;
const WORD TetheringIdentifierSize = 6;
const size_t SmallestElement = 14; // the three OUI bytes, the type, one attribute with the identifier

const int MaxAttempts = 3;

WORD ReadWord(const BYTE *data)
{
    return static_cast<WORD>(data[0] | (data[1] << 8));
}

bool HasTetheringIdentifier(const BYTE *data, size_t size)
{
    if ((size < SmallestElement) || (memcmp(data, MicrosoftOui, sizeof(MicrosoftOui)) != 0) || (data[3] != TetheringType))
    {
        return false;
    }

    //
    // Attributes: type, size, value. The original looks for the next one only if there is room for an identifier.
    //
    for (size_t position = 4; position + 4 + TetheringIdentifierSize <= size;)
    {
        const WORD type = ReadWord(data + position);
        const WORD length = ReadWord(data + position + 2);
        if ((type == TetheringIdentifier) && (length == TetheringIdentifierSize))
        {
            return true;
        }
        position += 4 + length;
    }
    return false;
}
}

bool IsPhoneHotspot(const BYTE *elements, size_t size)
{
    for (size_t position = 0; position + 2 <= size;)
    {
        const BYTE id = elements[position];
        const size_t length = elements[position + 1];
        position += 2;
        if (length > size - position)
        {
            return false;
        }
        if ((id == VendorElement) && HasTetheringIdentifier(elements + position, length))
        {
            return true;
        }
        position += length;
    }
    return false;
}

void HotspotStandby::EnterStandby(DWORD timeout, ULONGLONG now)
{
    m_standby = true;
    m_timeout = timeout;
    Evaluate(now);
}

void HotspotStandby::ExitStandby(ULONGLONG now)
{
    m_standby = false;
    m_timeUp = false;
    m_deadline = 0;

    //
    // Is the phone still there? The scan also finds the ones that were left.
    //
    for (const WifiAdapter &adapter : m_wifi.Adapters())
    {
        const bool left = std::any_of(m_left.begin(), m_left.end(),
                                      [&](const Left &entry) { return IsEqualGUID(entry.adapter, adapter.id) != FALSE; });
        if (adapter.hotspot || left)
        {
            m_wifi.Scan(adapter.id);
        }
    }
    Evaluate(now);
}

void HotspotStandby::Evaluate(ULONGLONG now)
{
    const std::vector<WifiAdapter> adapters = m_wifi.Adapters();
    if (!m_standby)
    {
        Rejoin(adapters);
        return;
    }

    if ((m_deadline != 0) && (now >= m_deadline))
    {
        m_deadline = 0;
        m_timeUp = true;
    }

    const bool connected =
        std::any_of(adapters.begin(), adapters.end(), [](const WifiAdapter &adapter) { return adapter.hotspot; });
    if (m_timeUp)
    {
        //
        // Until standby ends no hotspot is allowed, also not one that comes later
        //
        for (const WifiAdapter &adapter : adapters)
        {
            if (adapter.hotspot)
            {
                Block(adapter);
            }
        }
    }
    else if (!connected)
    {
        m_deadline = 0;
    }
    else if (m_deadline == 0)
    {
        m_deadline = now + m_timeout;
    }
}

DWORD HotspotStandby::Wait(ULONGLONG now) const
{
    if (m_deadline == 0)
    {
        return INFINITE;
    }
    return (now >= m_deadline) ? 0 : static_cast<DWORD>(std::min<ULONGLONG>(m_deadline - now, INFINITE - 1));
}

void HotspotStandby::Block(const WifiAdapter &adapter)
{
    if (!m_wifi.Disconnect(adapter.id) || adapter.profile.empty())
    {
        return;
    }

    m_left.erase(std::remove_if(m_left.begin(), m_left.end(),
                                [&](const Left &entry) { return IsEqualGUID(entry.adapter, adapter.id) != FALSE; }),
                 m_left.end());
    m_left.push_back({adapter.id, adapter.profile, 0});
}

//
// An adapter that found another network in the meantime keeps it.
//
void HotspotStandby::Rejoin(const std::vector<WifiAdapter> &adapters)
{
    for (auto entry = m_left.begin(); entry != m_left.end();)
    {
        const auto adapter = std::find_if(adapters.begin(), adapters.end(), [&](const WifiAdapter &candidate) {
            return IsEqualGUID(candidate.id, entry->adapter) != FALSE;
        });
        if (((adapter != adapters.end()) && adapter->connected) || (entry->attempts == MaxAttempts))
        {
            entry = m_left.erase(entry);
            continue;
        }
        if ((adapter != adapters.end()) && m_wifi.IsInRange(entry->adapter, entry->profile))
        {
            entry->attempts++;
            m_wifi.Connect(entry->adapter, entry->profile);
        }
        ++entry;
    }
}
