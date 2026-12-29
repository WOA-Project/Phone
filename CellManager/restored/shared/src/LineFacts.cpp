/*++

Module Name:

    LineFacts.cpp

Abstract:

    What the lines reported, see LineFacts.h. The places in the configuration of a line and in the
    two structures are those of PhoneLine::OnConfigurationChanged, GetLineInfo and
    GetLineServiceInfo of the 23595 phone service.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "LineFacts.h"
#include <algorithm>
#include <exception>

namespace
{
const HRESULT NotFound = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);

//
// PH_CHANGEEVENT of 23595
//
const int EventLineInfo = 8;
const int EventVoicemailConnection = 10;

bool IsLess(const GUID& a, const GUID& b)
{
    return memcmp(&a, &b, sizeof(GUID)) < 0;
}

int NumberAt(const OldLineConfig& config, size_t offset)
{
    int number;
    CopyMemory(&number, config.Data + offset, sizeof(number));
    return number;
}

PCWSTR TextAt(const OldLineConfig& config, size_t offset)
{
    return reinterpret_cast<const WCHAR *>(config.Data + offset);
}

//
// The original failed for a text that is too long. Here it is cut, as one long name should not
// take the rest away.
//
template <size_t Size>
void Copy(WCHAR (&target)[Size], PCWSTR text)
{
    wcsncpy_s(target, (text != nullptr) ? text : L"", _TRUNCATE);
}

class Guard
{
    SRWLOCK& m_lock;

public:
    explicit Guard(SRWLOCK& lock) : m_lock(lock)
    {
        AcquireSRWLockExclusive(&m_lock);
    }

    ~Guard()
    {
        ReleaseSRWLockExclusive(&m_lock);
    }

    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
};
}

LineFacts::LineFacts() : m_lines(IsLess)
{
}

void LineFacts::SetChanged(const Changed& changed)
{
    Changed old(changed); // the old one ends without the lock
    const Guard guard(m_lock);
    m_changed.swap(old);
}

template <class Function>
bool LineFacts::Update(const GUID& line, Function function)
{
    const Guard guard(m_lock);
    const auto found = m_lines.find(line);
    if (found == m_lines.end())
    {
        return false;
    }
    function(*found->second);
    return true;
}

void LineFacts::AddLine(const GUID& line, const GUID& type)
try
{
    auto added = std::make_unique<Line>();
    added->Info.Id = line;
    added->Info.Type = type;
    added->Info.Color = -1;
    const Guard guard(m_lock);
    m_lines[line] = std::move(added);
}
catch (const std::exception&)
{
}

void LineFacts::RemoveLine(const GUID& line)
{
    const Guard guard(m_lock);
    m_lines.erase(line);
}

void LineFacts::OnLineState(const GUID& line, int serviceOn, int technology, int emergencyMode, int p6, int p7,
                            int features, int capabilities)
{
    Update(line, [&](Line& known) {
        LineServiceInfo& service = known.Service;
        service.ServiceOn = serviceOn;
        service.Technology = technology;
        service.EmergencyMode = emergencyMode;
        service.Value6 = p6;
        service.Value7 = p7;
        service.Features = features;
        service.Capabilities = capabilities;
    });
}

void LineFacts::OnRegistration(const GUID& line, PCWSTR operatorName, PCWSTR c, PCWSTR country, int e, int f, int g,
                               const int *h)
{
    Update(line, [&](Line& known) {
        LineServiceInfo& service = known.Service;
        Copy(service.Operator, operatorName);
        Copy(service.Text12, c);
        Copy(service.Country, country);
        service.Registration = e;
        service.Value15 = f;
        service.Value16 = g;
        if (h != nullptr)
        {
            service.Value17 = h[0];
            service.Value42 = h[1];
        }
    });
}

void LineFacts::OnSignalStrength(const GUID& line, int strength)
{
    Update(line, [&](Line& known) { known.Service.SignalStrength = strength; });
}

void LineFacts::OnConfiguration(const GUID& line, const OldLineConfig& config)
try
{
    const DWORD fields = config.Fields();
    std::wstring voicemailNumber;

    //
    // Prepare the separate voicemail copy before updating either view.
    // Its 64 WCHAR field ends at property 43 in the provider packet.
    //
    if (fields & OldLineConfig::VoicemailNumber)
    {
        PCWSTR number = TextAt(config, 2604);
        voicemailNumber.assign(number, wcsnlen(number, 63));
    }

    Update(line, [&](Line& known) {
        LineInfo& info = known.Info;

        if (fields & OldLineConfig::VoicemailNumber)
        {
            Copy(info.VoicemailNumber, voicemailNumber.c_str());
            known.VoicemailNumber.swap(voicemailNumber);
        }
        if (fields & OldLineConfig::PhoneNumber)
        {
            Copy(info.PhoneNumber, TextAt(config, 4));
        }

        //
        // The forwarding switch and its destination change independently.
        //
        if (fields & OldLineConfig::ForwardingOn)
        {
            info.ForwardingOn = NumberAt(config, 1176);
        }
        if (fields & OldLineConfig::ForwardingNumber)
        {
            Copy(info.ForwardingNumber, TextAt(config, 1180));
        }

        if (fields & OldLineConfig::Text27)
        {
            Copy(info.Text27, TextAt(config, 132));
        }
        if (fields & OldLineConfig::Text29)
        {
            Copy(info.Text29, TextAt(config, 656));
        }
        if (fields & OldLineConfig::Color)
        {
            info.Color = NumberAt(config, 652);
        }
        if (fields & OldLineConfig::Value32)
        {
            info.Value32 = NumberAt(config, 1308);
        }
        if (fields & OldLineConfig::LineName)
        {
            Copy(info.Text33, TextAt(config, 1312));
        }

        if (fields & OldLineConfig::Value37)
        {
            info.Value37 = NumberAt(config, 2600);
        }
        if (fields & OldLineConfig::Value43)
        {
            info.Value43 = NumberAt(config, 2732);
        }
        if (fields & OldLineConfig::Value50)
        {
            info.Value50 = NumberAt(config, 2736);
        }
        if (fields & OldLineConfig::Country)
        {
            info.Value44 = NumberAt(config, 2740);
        }
    });
}
catch (const std::exception&)
{
}

void LineFacts::OnVoicemailSetUp(const GUID& line, int state)
{
    Update(line, [&](Line& known) { known.Info.VoicemailSetUp = state; });
}

void LineFacts::OnVoicemailConnection(const GUID& line, int state)
try
{
    Changed changed;
    if (Update(line, [&](Line& known) {
            known.Info.VoicemailConnection = state;
            changed = m_changed;
        }) &&
        changed)
    {
        changed(line, EventVoicemailConnection);
    }
}
catch (const std::exception&)
{
}

void LineFacts::OnVoicemailCount(const GUID& line, int count)
try
{
    Changed changed;
    if (Update(line, [&](Line& known) {
            known.Info.VoicemailCount = count;
            changed = m_changed;
        }) &&
        changed)
    {
        changed(line, EventLineInfo);
    }
}
catch (const std::exception&)
{
}

HRESULT LineFacts::GetInfo(const GUID& line, LineInfo *info)
{
    return Update(line, [&](const Line& known) { *info = known.Info; }) ? S_OK : NotFound;
}

HRESULT LineFacts::GetServiceInfo(const GUID& line, LineServiceInfo *info)
{
    return Update(line, [&](const Line& known) { *info = known.Service; }) ? S_OK : NotFound;
}

HRESULT LineFacts::GetVoicemailNumber(const GUID& line, std::wstring& number)
{
    return Update(line, [&](const Line& known) { number = known.VoicemailNumber; }) ? S_OK : NotFound;
}

bool LineFacts::FindEmergencyLine(GUID *line)
{
    AcquireSRWLockShared(&m_lock);
    const auto found = std::find_if(m_lines.begin(), m_lines.end(),
                                    [](const auto& known) { return known.second->Service.EmergencyMode != 0; });
    const bool any = (found != m_lines.end());
    if (any)
    {
        *line = found->first;
    }
    ReleaseSRWLockShared(&m_lock);
    return any;
}
