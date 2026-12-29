/*++

Module Name:

    LineShim.h

Abstract:

    Shared parts of LineFactoryShim.dll.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "PhoneLine.h"
#include "Object.h"

extern HMODULE g_module;

enum ServiceShape
{
    ServiceUnknown,
    ServiceOld,         // before 20150: the provider fits as it is
    ServiceExtended,    // 20150 to 25163: three more line methods
    ServiceNoMailbox,   // 25227: without visual voicemail and quiet hours
    ServiceNoCodes,     // 25300: also without service codes and emergency numbers
    ServiceEarlyMiddle, // 25346: also without sounds, notices and history
    ServiceMiddle,      // 25905 to 29648
    ServiceReduced      // see PhoneLine.h
};

//
// What the service still does by itself
//
inline bool DoesEverything(ServiceShape shape)
{
    return (shape == ServiceOld) || (shape == ServiceExtended);
}

inline bool DoesServiceCodes(ServiceShape shape) // also emergency mode and the sound of cellular calls
{
    return DoesEverything(shape) || (shape == ServiceNoMailbox);
}

inline bool DoesCallHistory(ServiceShape shape) // also sounds, notices, contacts and voicemail
{
    return DoesServiceCodes(shape) || (shape == ServiceNoCodes);
}

//
// The emergency numbers of the modem: SpecialNumberList of the phone service of 23595.
//
class SpecialNumberList : public Object<EmergencyModeChanges>
{
    SRWLOCK m_lock = SRWLOCK_INIT;
    WCHAR (*m_numbers)[ARRAYSIZE(EmergencyNumber::Number) + 1] = nullptr;
    ULONG m_count = 0;
    CellularRoot *m_root = nullptr;

    ~SpecialNumberList();

public:
    HRESULT Initialize(IUnknown *cellularFactory);
    void Shutdown();
    bool IsEmergencyNumber(PCWSTR number);
    bool HasNumbers();

    STDMETHODIMP OnEmergencyModeChanged() override;
    STDMETHODIMP OnEmergencyNumberListChanged(const EmergencyNumberList *list) override;
};

// Convert.cpp
void ConvertCallUpdate(const OldCallUpdate& from, MidCallUpdate& to);
void ConvertCallUpdate(const OldCallUpdate& from, NewCallUpdate& to);
void ConvertLineConfig(const OldLineConfig& from, MidLineConfig& to);
void ConvertLineConfig(const OldLineConfig& from, NewLineConfig& to);

// Loader.cpp
HRESULT GetProviderClassObject(ServiceShape shape, REFCLSID classId, REFIID iid, void **object);

// PhoneUtil.cpp
FARPROC GetPhoneUtilFunction(PCSTR name);

template <class Function>
Function PhoneUtilFunction(PCSTR name)
{
    return reinterpret_cast<Function>(reinterpret_cast<void *>(GetPhoneUtilFunction(name)));
}

// ServiceShape.cpp
ServiceShape GetServiceShape();

// Lines.cpp
class CallHistory;
class CallProgress;
class PhoneWnfPublisher;
class SystemEventTriggers;
class RecordingControl;
class PhoneCommands;
class LineFacts;
class EmergencyMode;

struct LineContext
{
    SpecialNumberList *Numbers;
    CallProgress *Progress; // null: this PC has no lines of a SIM
    CallHistory *History;   // as Progress
    PhoneWnfPublisher *Publisher; // only for the lines of a SIM
    SystemEventTriggers *Triggers; // null: the service does service codes
    RecordingControl *Recording;   // null: the service has its own
    PhoneCommands *Commands;       // null: as Progress
    LineFacts *Facts;              // as Commands
    EmergencyMode *Emergency;      // as Commands. Also null: the service does it
    GUID LineId;
    ServiceShape Shape;
};

HRESULT CreateLine(ServiceShape shape, IUnknown *provider, const LineContext& context, IUnknown **line);
