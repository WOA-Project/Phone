/*++

Module Name:

    PhoneFront.h

Abstract:

    Lets apps use what this module brings back: PhoneRpcServer of the phone service until 23595,
    as far as it is gone. See rpc\PhoneFront.idl for the functions, and PhoneOm.dll for the client.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "CallProgress.h"
#include "EmergencyMode.h"
#include "LineFacts.h"
#include "PhoneCommands.h"
#include "PhoneFrontTypes.h"
#include "RecordingControl.h"
#include "PhoneFront_h.h"
#include "PhoneFrontPublic_h.h"
#include <deque>

//
// PhoneServiceListener: keeps the notices for one client
//
class FrontListener : public Object<IUnknown>
{
    SRWLOCK m_lock = SRWLOCK_INIT;
    std::vector<int> m_events; // 0 in it: all
    std::deque<FRONT_NOTICE> m_notices;
    GUID m_name = {};
    HANDLE m_available = nullptr;
    bool m_lost = false;

    ~FrontListener();

public:
    HRESULT Initialize(const int *events, UINT count);

    //
    // The client does not want it any more, or is gone. Virtual, because RPC can tell the copy of this
    // module that it does not belong to, see PhoneFront::StartServer.
    //
    virtual void Close();
    const GUID& GetName() const
    {
        return m_name;
    }
    void Notify(const FRONT_NOTICE& notice);
    HRESULT GetNotice(FRONT_NOTICE *notice, int *lost);
};

class PhoneFront : public Object<IUnknown>
{
    ComPtr<PhoneCommands> m_commands;
    ComPtr<RecordingControl> m_recording; // null: the service has its own, or it is not a factory for SIMs
    ComPtr<LineFacts> m_facts;
    ComPtr<CallHistory> m_history;
    ComPtr<EmergencyMode> m_emergency;
    CallProgress *const m_progress;
    SpecialNumberList *const m_numbers;

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::vector<ComPtr<FrontListener>> m_listeners;
    GUID m_foreground = {};

    std::vector<RPC_IF_HANDLE> m_interfaces; // that are registered
    UUID m_id = {};

    ~PhoneFront();
    void OnFailed(const GUID& line, DWORD verb, int setting);
    HRESULT StartServer(const GUID& factory);

public:
    PhoneFront(PhoneCommands *commands, RecordingControl *recording, LineFacts *facts, EmergencyMode *emergency,
               CallProgress *progress, SpecialNumberList *numbers, CallHistory *history);

    //
    // The class id of the factory tells the servers in one process apart.
    //
    HRESULT Start(const GUID& factory);
    void Shutdown();

    void Notify(int event, const GUID& line, DWORD value);
    HRESULT AddListener(const int *events, UINT count, FrontListener **listener);
    void RemoveListener(FrontListener *listener);

    HRESULT CallCommand(DWORD verb, DWORD callId, DWORD other);
    HRESULT SendText(DWORD callId, PCWSTR text);
    HRESULT LineCommand(DWORD command, const GUID& line, DWORD value);
    HRESULT GetSimDetails(const GUID& line, FRONT_SIM_DETAILS *details);
    HRESULT GetPlaceText(DWORD which, const GUID& line, PWSTR text, UINT size);
    HRESULT AskLine(DWORD question, const GUID& line, int *first, DWORD *second);
    HRESULT GetLineText(DWORD which, const GUID& line, PWSTR text, UINT size);
    HRESULT GetBrandingText(DWORD which, const GUID& line, PWSTR text, UINT size);
    HRESULT GetAggregateBranding(int *known, int *color);
    HRESULT CallVoicemail(const GUID& line);
    HRESULT IsVideoSwitchUsable(const GUID& line, int *usable);
    HRESULT GetVideoCapabilities(const GUID& defaultLine, PCWSTR number, int *capabilities);

    PhoneCommands *Commands() const
    {
        return m_commands.Get();
    }
    RecordingControl *Recording() const
    {
        return m_recording.Get();
    }
    LineFacts *Facts() const
    {
        return m_facts.Get();
    }
    bool IsEmergencyNumber(PCWSTR number)
    {
        return m_numbers->IsEmergencyNumber(number);
    }
};

// PhoneFrontServer.cpp
void SetPhoneFront(PhoneFront *front); // null: none

// DialAssist.cpp
HRESULT ReadVoicemailNumbers(PCWSTR line, PWSTR number, UINT numberSize, PWSTR own, UINT ownSize, int *overridden);
HRESULT MapDialPrefix(bool toPlus, PCWSTR number, PCWSTR operatorNumber, PCWSTR country, PWSTR result, UINT size);
HRESULT GetAssistedDialNumber(PCWSTR number, int international, PCWSTR operatorNumber, PWSTR result, UINT size);
HRESULT GetAssistedDialSetting(int *setting);
HRESULT GetTelUri(PCWSTR number, PCWSTR country, PWSTR uri, UINT size);
HRESULT CreateBrandingText(const LineInfo& info, const LineServiceInfo& service, PWSTR text, UINT size);
HRESULT CreatePlaceText(DWORD which, const LineInfo& info, const LineServiceInfo& service, PWSTR text, UINT size);
int AskPhone(DWORD question); // FrontDeviceQuestion
bool IsTextPhoneOn();
