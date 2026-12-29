/*++

Module Name:

    LineFacts.h

Abstract:

    What the lines reported, as PhoneLine of the phone service kept it until 23595. Newer services
    forgot a part of it: the voicemail, the call forwarding, the emergency callback mode and
    others.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "LineShim.h"
#include "PhoneFrontTypes.h"
#include <functional>
#include <map>
#include <memory>
#include <string>

enum LineFeature : int
{
    FeatureVideoSwitch = 0x8,
    FeatureVideoCallingOn = 0x100
};

enum LineCapability : int
{
    CapabilityEmergencyMode = 0x40
};

class LineFacts : public Object<IUnknown>
{
public:
    using Changed = std::function<void(const GUID& line, int event)>;

private:
    struct Line
    {
        LineInfo Info = {};
        LineServiceInfo Service = {};
        std::wstring VoicemailNumber; // can be longer than the one in Info
    };

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::map<GUID, std::unique_ptr<Line>, bool (*)(const GUID&, const GUID&)> m_lines;
    Changed m_changed;

    template <class Function>
    bool Update(const GUID& line, Function function);

public:
    LineFacts();
    void SetChanged(const Changed& changed); // called without a lock

    //
    // From the lines
    //
    void AddLine(const GUID& line, const GUID& type);
    void RemoveLine(const GUID& line);
    void OnLineState(const GUID& line, int serviceOn, int technology, int emergencyMode, int p6, int p7,
                     int features, int capabilities);
    void OnRegistration(const GUID& line, PCWSTR operatorName, PCWSTR c, PCWSTR country, int e, int f, int g,
                        const int *h);
    void OnSignalStrength(const GUID& line, int strength);
    void OnConfiguration(const GUID& line, const OldLineConfig& config);
    void OnVoicemailSetUp(const GUID& line, int state);
    void OnVoicemailConnection(const GUID& line, int state);
    void OnVoicemailCount(const GUID& line, int count);

    HRESULT GetInfo(const GUID& line, LineInfo *info);
    HRESULT GetServiceInfo(const GUID& line, LineServiceInfo *info);
    bool FindEmergencyLine(GUID *line); // in emergency callback mode
    HRESULT GetVoicemailNumber(const GUID& line, std::wstring& number);
};
