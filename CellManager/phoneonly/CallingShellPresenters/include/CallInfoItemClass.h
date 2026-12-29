/*++

Module Name:

    CallInfoItemClass.h

Abstract:

    The two classes behind ICallInfoItem. Only CallInfoItem*.cpp and ConferenceInfoItem.cpp need
    this file, the others use CallInfoItem.h.

Environment:

    User mode, ARM64

--*/

#pragma once
#include "CallInfoItem.h"
#include "EventSinks.h"
#include <wrl/client.h>
#include <wrl/implements.h>
#include <vector>

//
// What was typed in a real-time text call: the last 20480 characters
//
class TypedText
{
public:
    HRESULT Append(const Text &text);
    PCWSTR Get() const { return m_characters.empty() ? L"" : m_characters.data(); }

private:
    static const size_t MaximumLength = 0x5000;

    //
    // With the 0 at the end, or empty
    //
    std::vector<WCHAR> m_characters;
};

//
// The names of these come from the server of the spam filter apps. {b9e511fc-...} is a class of the
// phone that knows its installed apps.
//
MIDL_INTERFACE("2925390a-d947-4062-9dad-cf6f60e6a707")
IPhoneApp : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTexts(BSTR *name, BSTR *second) = 0;                       // 6
};

MIDL_INTERFACE("698d57c2-292d-4cf3-b73c-d95a6922ed9a")
IPhoneAppsByProduct : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetApp(GUID product, IUnknown **app) = 0;                     // 9
};

MIDL_INTERFACE("d83400e1-a7a6-4990-9b84-10490aff2063")
IPhoneAppsById : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetApp(BSTR id, IPhoneApp **app) = 0;                         // 3
};

const int UnknownNumberType = static_cast<int>(0xffff0002);

class CallInfoItem
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ICallInfoItem>
{
public:
    ~CallInfoItem();
    HRESULT Initialize();                                           // slot 159

    IFACEMETHODIMP AddListener(ICallInfoItemListener *listener) override;
    IFACEMETHODIMP RemoveListener(ICallInfoItemListener *listener) override;
    IFACEMETHODIMP Update(const PhoneCallInfo *info) override;
    IFACEMETHODIMP UpdateLineInfo() override;
    IFACEMETHODIMP UpdateServiceInfo() override;
    IFACEMETHODIMP UpdateActions() override;

    IFACEMETHODIMP_(PhoneCallId) GetCallId() override;
    IFACEMETHODIMP_(PhoneCallId) GetConferenceId() override;
    IFACEMETHODIMP GetDisplayName(Text *name) override;
    IFACEMETHODIMP GetNumber(Text *number) override;
    IFACEMETHODIMP GetHiddenCallerText(Text *text) override;
    IFACEMETHODIMP GetNumberLabel(Text *label) override;
    IFACEMETHODIMP_(int) GetNumberType() override;
    IFACEMETHODIMP_(BOOL) IsCallerIdAvailable() override;
    IFACEMETHODIMP GetContactId(PhoneContactId *contact) override;
    IFACEMETHODIMP_(PhoneCallState) GetState() override;
    IFACEMETHODIMP_(PhoneCallEndReason) GetEndReason() override;
    IFACEMETHODIMP_(DWORD) GetValue6588() override;
    IFACEMETHODIMP_(DWORD) GetRealTimeTextState() override;
    IFACEMETHODIMP_(PhoneUpgradeState) GetUpgradeState() override;
    IFACEMETHODIMP_(PhoneCallKind) GetKind() override;
    IFACEMETHODIMP GetPicturePath(Text *path) override;
    IFACEMETHODIMP GetRingtonePath(Text *path) override;
    IFACEMETHODIMP GetStartTime(FILETIME *time) override;
    IFACEMETHODIMP GetEndTime(FILETIME *time) override;
    IFACEMETHODIMP_(BOOL) HasSystemType6Or8() override;
    IFACEMETHODIMP GetText1912(Text *text) override;
    IFACEMETHODIMP_(DWORD) GetValue3032() override;
    IFACEMETHODIMP_(GUID) GetLine() override;
    IFACEMETHODIMP_(int) GetTechnology() override;
    IFACEMETHODIMP_(BOOL) IsConference() override;
    IFACEMETHODIMP GetParticipants(TextList *names, NumberList *calls, NumberList *remotelyHeld) override;
    IFACEMETHODIMP GetBrandingText(Text *text) override;
    IFACEMETHODIMP GetBrandingLogo(Text *path) override;
    IFACEMETHODIMP_(DWORD) GetVideoPreconditions() override;
    IFACEMETHODIMP GetAudioCodec(DWORD *codec) override;
    IFACEMETHODIMP GetVideoQuality(DWORD *quality) override;
    IFACEMETHODIMP_(DWORD) GetVideoCapabilities() override;
    IFACEMETHODIMP_(DWORD) GetVideoRequest() override;
    IFACEMETHODIMP_(DWORD) GetVideoRequestResult() override;
    IFACEMETHODIMP_(DWORD) GetValue3800() override;
    IFACEMETHODIMP GetValue3804(DWORD *result) override;
    IFACEMETHODIMP_(DWORD) GetValue3808() override;
    IFACEMETHODIMP_(BOOL) HasFlagBit5() override;
    IFACEMETHODIMP SetMark1() override;
    IFACEMETHODIMP_(BOOL) HasMark1() override;
    IFACEMETHODIMP_(void) SetMark2() override;
    IFACEMETHODIMP_(BOOL) HasMark2() override;
    IFACEMETHODIMP_(BOOL) IsForwarded() override;
    IFACEMETHODIMP_(BOOL) HasFlagBit7() override;
    IFACEMETHODIMP_(BOOL) IsWaitingCall() override;
    IFACEMETHODIMP GetTime3004(FILETIME *time) override;
    IFACEMETHODIMP GetForwardedFrom(Text *number) override;
    IFACEMETHODIMP_(BOOL) IsNameFromNumber() override;
    IFACEMETHODIMP_(BOOL) IsVideoCall() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextCall() override;
    IFACEMETHODIMP GetNumberLocation(Text *text) override;
    IFACEMETHODIMP GetText416(Text *text) override;
    IFACEMETHODIMP GetOriginLocation(Text *text) override;
    IFACEMETHODIMP GetOriginDescription(Text *text) override;
    IFACEMETHODIMP_(DWORD) GetBlockState() override;
    IFACEMETHODIMP GetBlockingAppId(Text *id) override;
    IFACEMETHODIMP GetBlockReason(Text *reason) override;
    IFACEMETHODIMP GetBlockingAppTexts(Text *name, Text *reason) override;
    IFACEMETHODIMP GetText3844(Text *text) override;
    IFACEMETHODIMP GetText4100(Text *text) override;
    IFACEMETHODIMP_(BOOL) IsOutgoing() override;
    IFACEMETHODIMP_(BOOL) IsBlocked() override;
    IFACEMETHODIMP_(BOOL) IsBlockedWithValue5244() override;
    IFACEMETHODIMP_(BOOL) IsUnblockedVideoCall() override;
    IFACEMETHODIMP_(BOOL) IsVideoRequested() override;
    IFACEMETHODIMP_(DWORD) HasSeveralSims() override;
    IFACEMETHODIMP_(BOOL) IsEmergencyCall() override;
    IFACEMETHODIMP_(BOOL) HasFlagBit2() override;
    IFACEMETHODIMP_(BOOL) HasFlagBit14() override;
    IFACEMETHODIMP_(BOOL) IsUpgradePreparing() override;
    IFACEMETHODIMP_(BOOL) IsUpgradeConfirmationNeeded() override;
    IFACEMETHODIMP_(BOOL) SupportsHold() override;
    IFACEMETHODIMP_(int) GetSimSlot() override;
    IFACEMETHODIMP_(int) GetLineValue1752() override;
    IFACEMETHODIMP_(DWORD) GetValue6584() override;
    IFACEMETHODIMP_(DWORD) GetRecordingState() override;
    IFACEMETHODIMP_(BOOL) IsNetworkConference() override;
    IFACEMETHODIMP_(PhoneCallTransferState) GetTransferState() override;
    IFACEMETHODIMP GetText5252(Text *text) override;
    IFACEMETHODIMP_(BOOL) IsRemotelyHeld() override;
    IFACEMETHODIMP GetReceivedText(Text *text) override;
    IFACEMETHODIMP GetRemoteText(Text *text) override;
    IFACEMETHODIMP GetLocalText(Text *text) override;
    IFACEMETHODIMP AppendLocalText(const Text &text) override;
    IFACEMETHODIMP AppendReceivedText() override;

    IFACEMETHODIMP_(BOOL) CanDial() override;
    IFACEMETHODIMP_(BOOL) CanAnswer() override;
    IFACEMETHODIMP_(BOOL) CanReject() override;
    IFACEMETHODIMP_(BOOL) CanAnswerAndEnd() override;
    IFACEMETHODIMP_(BOOL) CanEnd() override;
    IFACEMETHODIMP_(BOOL) CanTurnSpeakerOn() override;
    IFACEMETHODIMP_(BOOL) CanTurnSpeakerOff() override;
    IFACEMETHODIMP_(BOOL) CanMute() override;
    IFACEMETHODIMP_(BOOL) CanUpgradeToRealTimeText() override;
    IFACEMETHODIMP_(BOOL) CanDowngradeFromRealTimeText() override;
    IFACEMETHODIMP_(BOOL) CanUnmute() override;
    IFACEMETHODIMP_(BOOL) CanHold() override;
    IFACEMETHODIMP_(BOOL) CanResume() override;
    IFACEMETHODIMP_(BOOL) CanConference() override;
    IFACEMETHODIMP_(BOOL) CanFlash() override;
    IFACEMETHODIMP_(BOOL) CanSwap() override;
    IFACEMETHODIMP_(BOOL) CanTurnBluetoothOn() override;
    IFACEMETHODIMP_(BOOL) CanTurnBluetoothOff() override;
    IFACEMETHODIMP_(BOOL) CanTalkPrivately() override;
    IFACEMETHODIMP_(BOOL) IsDtmfWaitPending() override;
    IFACEMETHODIMP_(BOOL) CanDropFromConference() override;
    IFACEMETHODIMP_(BOOL) CanTurnLocalVideoOff() override;
    IFACEMETHODIMP_(BOOL) CanTurnLocalVideoOn() override;
    IFACEMETHODIMP_(BOOL) CanAddVideo() override;
    IFACEMETHODIMP_(BOOL) CanDropVideo() override;
    IFACEMETHODIMP_(BOOL) CanAcceptVideo() override;
    IFACEMETHODIMP_(BOOL) CanRejectVideo() override;
    IFACEMETHODIMP_(BOOL) CanPauseVideo() override;
    IFACEMETHODIMP_(BOOL) CanStartRecording() override;
    IFACEMETHODIMP_(BOOL) CanPauseRecording() override;
    IFACEMETHODIMP_(BOOL) CanTransfer() override;
    IFACEMETHODIMP_(int) GetWiredHeadsetState() override;
    IFACEMETHODIMP_(BOOL) IsValue4972Set() override;

    IFACEMETHODIMP Answer(BOOL upgradeToRealTimeText, BOOL realTimeText, DWORD kind, BOOL endActiveCall) override;
    IFACEMETHODIMP AnswerRealTimeText(DWORD kind, BOOL endActiveCall) override;
    IFACEMETHODIMP Reject() override;
    IFACEMETHODIMP EndActiveAndAnswer(DWORD kind) override;
    IFACEMETHODIMP End() override;
    IFACEMETHODIMP SetHold(BOOL hold) override;
    IFACEMETHODIMP Conference() override;
    IFACEMETHODIMP Flash() override;
    IFACEMETHODIMP Swap() override;
    IFACEMETHODIMP SendPendingDtmf() override;
    IFACEMETHODIMP SendRealTimeText(PCWSTR text) override;
    IFACEMETHODIMP AcceptRealTimeText() override;
    IFACEMETHODIMP UpgradeToRealTimeText() override;
    IFACEMETHODIMP DowngradeFromRealTimeText() override;
    IFACEMETHODIMP StartDtmf(WCHAR tone, UINT option) override;
    IFACEMETHODIMP StopDtmf(WCHAR tone) override;
    IFACEMETHODIMP SendDtmf(PCWSTR tones, UINT length) override;
    IFACEMETHODIMP SetLocalVideo(BOOL on) override;
    IFACEMETHODIMP AddVideo() override;
    IFACEMETHODIMP DropVideo() override;
    IFACEMETHODIMP AcceptVideo() override;
    IFACEMETHODIMP RejectVideo() override;
    IFACEMETHODIMP SetVideoPaused(BOOL paused) override;
    IFACEMETHODIMP StartRecording() override;
    IFACEMETHODIMP PauseRecording() override;
    IFACEMETHODIMP Transfer() override;
    IFACEMETHODIMP_(BOOL) IsEndRequested() override;
    IFACEMETHODIMP RepeatCallerIdLookup() override;
    IFACEMETHODIMP InitiateUpgrade() override;
    IFACEMETHODIMP ConfirmUpgrade() override;
    IFACEMETHODIMP CancelUpgrade() override;

protected:
    HRESULT Notify(CallInfoChange change);                          // slot 160
    static HRESULT BuildDisplayName(const PhoneCallInfo &info, Text *name, BOOL *fromNumber);
    static HRESULT ClearText(Text *text);

    HRESULT ReadText(PCWSTR field, Text *text);
    HRESULT ReadTime(const FILETIME &field, FILETIME *time);

    template <typename Value>
    Value Read(const Value &field)
    {
        ScopedLock lock(m_lock);
        return field;
    }

    CriticalSection m_lock;
    PhoneCallInfo m_info = {};

private:
    HRESULT CreateAppsById(IPhoneAppsById **apps);                  // slot 161
    HRESULT CreateAppsByProduct(IPhoneAppsByProduct **apps);        // slot 162
    HRESULT FindBlockingApp(IPhoneApp **app);
    HRESULT UpdateBranding();
    BOOL UpdateWaiting();
    void UpdateSystemType(const PhoneLineServiceInfo &service);
    void UpdateHoldSupport(const PhoneLineServiceInfo &service);
    DWORD ChooseAnswerKind(DWORD kind) const;

    ULONGLONG m_watchedFields = 0;                                  // see CallInfoFields.h
    Microsoft::WRL::ComPtr<IBrandingInfo> m_branding;
    Text m_brandingText;
    Text m_displayName;
    TypedText m_localText;
    TypedText m_remoteText;
    BOOL m_systemType6Or8 = FALSE;
    BOOL m_nameFromNumber = FALSE;
    BOOL m_waiting = FALSE;
    BOOL m_supportsHold = FALSE;
    BOOL m_dtmfWaitPending = FALSE;
    int m_actions[PhoneActionCount] = {};
    int m_wiredHeadset = 0;
    BOOL m_endRequested = FALSE;
    BOOL m_mark1 = FALSE;
    BOOL m_mark2 = FALSE;
    BOOL m_upgradeCancelled = FALSE;
    PhoneLineInfo m_line = {};
    PhoneLineServiceInfo m_service = {};
    bool m_phoneApiReady = false;
    EventSinks<ICallInfoItemListener> m_listeners;
};

//
// The calls of a conference. Most texts of a single call are empty here.
//
class ConferenceInfoItem : public CallInfoItem
{
public:
    HRESULT Initialize(const PhoneCallInfo &info);                  // slot 163

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;

    IFACEMETHODIMP Update(const PhoneCallInfo *info) override;
    IFACEMETHODIMP_(PhoneCallId) GetCallId() override;
    IFACEMETHODIMP_(PhoneCallId) GetConferenceId() override;
    IFACEMETHODIMP GetDisplayName(Text *name) override;
    IFACEMETHODIMP GetNumber(Text *number) override;
    IFACEMETHODIMP GetHiddenCallerText(Text *text) override;
    IFACEMETHODIMP GetNumberLabel(Text *label) override;
    IFACEMETHODIMP_(int) GetNumberType() override;
    IFACEMETHODIMP GetContactId(PhoneContactId *contact) override;
    IFACEMETHODIMP GetPicturePath(Text *path) override;
    IFACEMETHODIMP GetRingtonePath(Text *path) override;
    IFACEMETHODIMP_(BOOL) IsConference() override;
    IFACEMETHODIMP GetParticipants(TextList *names, NumberList *calls, NumberList *remotelyHeld) override;
    IFACEMETHODIMP_(BOOL) IsForwarded() override;
    IFACEMETHODIMP GetForwardedFrom(Text *number) override;
    IFACEMETHODIMP_(BOOL) IsVideoCall() override;
    IFACEMETHODIMP GetNumberLocation(Text *text) override;
    IFACEMETHODIMP GetText416(Text *text) override;
    IFACEMETHODIMP GetOriginLocation(Text *text) override;
    IFACEMETHODIMP GetOriginDescription(Text *text) override;
    IFACEMETHODIMP_(BOOL) IsEmergencyCall() override;
    IFACEMETHODIMP_(BOOL) IsNetworkConference() override;
    IFACEMETHODIMP RepeatCallerIdLookup() override;

private:
    BOOL UpdateConnectTime();

    FILETIME m_connectTime = {};                                    // of the first call that was answered
    BOOL m_hasConnectTime = FALSE;
};
