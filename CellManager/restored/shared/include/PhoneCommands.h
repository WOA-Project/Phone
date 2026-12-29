/*++

Module Name:

    PhoneCommands.h

Abstract:

    The commands of PhoneController that newer phone services do not have any more: merging and
    splitting calls, transferring them, text and video in a call, the voicemail of the network,
    call forwarding and a few settings of a line.

    The service lost visual voicemail in 25227, the voicemail number in 25346, and the rest after
    29639, or with a monthly update of 26100 and 28000.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "CallHistory.h"
#include "PhoneFrontTypes.h"
#include "PhoneLine.h"
#include "WorkQueue.h"
#include <wrl/client.h>
#include <functional>
#include <map>

using Microsoft::WRL::ComPtr;

class PhoneCommands : public Object<CallWatcher>
{
public:
    //
    // For those who want to know. Called without a lock.
    //
    struct Events
    {
        //
        // The verb or the setting is 0.
        //
        std::function<void(const GUID& lineId, DWORD verb, int setting, HRESULT result)> Failed;

        //
        // Video costs something and the user has not agreed yet. The answer goes to
        // ChargesConfirmedForAddVideo.
        //
        std::function<void(DWORD callId)> AskVideoCharges;

        std::function<void(const GUID& lineId, int setting, HRESULT result)> SettingModified;
    };

private:
    using LineMap = std::map<GUID, ComPtr<OldLine>, bool (*)(const GUID&, const GUID&)>;

    struct Request
    {
        DWORD Verb; // a CallVerb, or 0
        int Setting; // a LineSetting, or 0
        GUID Line;
    };

    struct TextState
    {
        std::wstring Waiting;
        bool Running = false; // the timer
        ULONG Round = 0;      // of the timer
        bool UpgradeLater = false;
    };

    struct ActionCall : KnownCall
    {
        DWORD Allowed; // the actions without those that make no sense now

        explicit ActionCall(const KnownCall& call) : KnownCall(call), Allowed(call.Actions)
        {
        }
    };

    CRITICAL_SECTION m_lock;
    ComPtr<WorkQueue> m_queue;
    LineMap m_lines;
    std::vector<ActionCall> m_calls;
    std::map<DWORD, TextState> m_texts;
    std::map<OPERATION, Request> m_requests;
    OPERATION m_lastRequest;
    DWORD m_allowed = 0; // of all calls together
    bool m_active = false;
    std::wstring m_alert;
    Events m_events;
    bool m_stopped = false;

    ~PhoneCommands();

    //
    // Under the lock
    //
    void UpdateVerbs();
    ActionCall *FindCall(DWORD id);
    ActionCall *FindCallOrMember(DWORD id);
    ActionCall *FindByStateAndVerb(DWORD state, DWORD verb);
    ActionCall *FindRelevantCall(DWORD verb);
    bool FindCallsForConference(DWORD *first, DWORD *second, GUID *line);
    HRESULT GetLine(const GUID& id, ComPtr<OldLine>& line);
    OPERATION NewRequest(const Request& request);

    HRESULT EndRequest(OPERATION op, HRESULT result);
    HRESULT DowngradeForConference(DWORD callId);
    HRESULT AddVideoNow(DWORD callId);
    HRESULT StartTextTimer(DWORD callId, TextState& text);
    void OnTextTimer(DWORD callId, ULONG round);
    HRESULT SendWaitingText(DWORD callId);
    void UpgradeWaitingCalls();

    template <class Function>
    HRESULT ExecuteVerb(DWORD callId, DWORD verb, Function function);
    template <class Interface, class Function>
    HRESULT CallLine(const GUID& lineId, const GUID& iid, Function function);

public:
    PhoneCommands();
    void Shutdown();
    void SetEvents(const Events& events);

    //
    // What the lines and the calls do
    //
    void AddLine(const GUID& lineId, IUnknown *line);
    void RemoveLine(const GUID& lineId);
    bool OnOperationComplete(HRESULT result, OPERATION op); // true: the service does not know it
    void OnHold(DWORD callId);
    void OnAlertText(PCWSTR text);
    bool HasCall(DWORD callId);
    bool HasActiveCall(); // more than held ones
    std::vector<DWORD> GetConferenceCalls(DWORD conference);
    HRESULT IsServiceBlocked(const GUID& lineId, DWORD *reason);
    void STDMETHODCALLTYPE OnCalls(const std::vector<KnownCall>& calls, bool changed) override;

    //
    // Calls. An id of a call can also be that of a conference, and 0 is the call the command
    // makes sense for.
    //
    HRESULT Conference(DWORD first, DWORD second);
    HRESULT Private(DWORD callId);
    HRESULT ExplicitCallTransfer(const GUID& lineId);
    HRESULT SetLocalVideo(DWORD callId, bool on);
    HRESULT AddVideo(DWORD callId);
    HRESULT ChargesConfirmedForAddVideo(DWORD callId, bool dontAskAgain);
    HRESULT DropVideo(DWORD callId);
    HRESULT AcceptVideo(DWORD callId);
    HRESULT RejectVideo(DWORD callId);
    HRESULT SetVideoPaused(DWORD callId, int paused);
    HRESULT SendRealTimeTextData(DWORD callId, PCWSTR text);
    HRESULT AcceptUpgradingRealTimeTextCall(DWORD callId);
    HRESULT UpgradeToRealTimeTextCall(DWORD callId);
    HRESULT DowngradeFromRealTimeTextCall(DWORD callId);

    //
    // Lines
    //
    HRESULT ModifyLineSetting(const GUID& lineId, int setting, const void *data, UINT size);
    HRESULT GetCellularApiComponentInfo(const GUID& lineId, void *info);
    HRESULT InitiateRetrievalOfCIDRestrictionSupport(const GUID& lineId);
    HRESULT RefreshCallForwardingState(const GUID& lineId);
    HRESULT ExitEmergencyCallbackMode(const GUID& lineId);
    HRESULT IsVoiceRoamingRestrictionActive(const GUID& lineId, int *active);
    HRESULT RefreshVideoCallingSetting(const GUID& lineId);
    HRESULT GetVideoCapabilitySharingSettings(const GUID& lineId, int *on, UINT *second);
    HRESULT SetVideoCapabilitySharingSettings(const GUID& lineId, UINT on);
    HRESULT GetNetworkAlertText(PWSTR text, UINT size);

    //
    // Visual voicemail
    //
    HRESULT ActivateVisualVoicemail(const GUID& lineId);
    HRESULT DeactivateVisualVoicemail(const GUID& lineId);
    HRESULT GetVoicemailAccessorCreationParams(const GUID& lineId, GUID *classId, PWSTR text, UINT size);
    HRESULT StartVoicemailSync(const GUID& lineId, DWORD reason);
    HRESULT SaveVvmPassword(const GUID& lineId, PCWSTR password);
    HRESULT IsVvmSetupComplete(const GUID& lineId, int *complete);
    HRESULT MarkVvmSetupComplete(const GUID& lineId, int complete);
    HRESULT GetSupportsLocalVvmConfig(const GUID& lineId, int *supported);
    HRESULT GetVisualVoicemailBranding(const GUID& lineId, PWSTR text, UINT size);
    HRESULT MarkDataAffinityNotificationSeen(const GUID& lineId);
};
