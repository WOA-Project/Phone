/*++

Module Name:

    CallProgressPresenterObject.h

Abstract:

    The class behind CallProgressPresenter.h. Its code is in the CallProgressPresenter*.cpp files.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <initializer_list>
#include <memory>
#include <new>
#include <vector>
#include <wrl/client.h>
#include "CallInfoItem.h"
#include "CallProgressNeeds.h"
#include "CallProgressPresenter.h"
#include "CameraPicker.h"
#include "Controller.h"
#include "DeferredCall.h"
#include "DialogInfo.h"
#include "EventSinks.h"
#include "Launcher.h"
#include "ListModel.h"
#include "ListPicker.h"
#include "OneShotTimer.h"
#include "PresenterObject.h"
#include "PresenterSupport.h"
#include "RingtonePlayer.h"
#include "SimSettings.h"
#include "Text.h"
#include "VideoCallAgent.h"
#include "VideoCallPresenter.h"
#include "VideoRequestPresenter.h"

//
// Why a call ended, by the texts that this window shows for them
//
const PhoneCallEndReason CallProgressReasonBusy = static_cast<PhoneCallEndReason>(1);
const PhoneCallEndReason CallProgressReasonCongestion = static_cast<PhoneCallEndReason>(9);
const PhoneCallEndReason CallProgressReasonDropped = static_cast<PhoneCallEndReason>(10);
const PhoneCallEndReason CallProgressReasonBrief = static_cast<PhoneCallEndReason>(11);     // the window goes after a second
const PhoneCallEndReason CallProgressReasonCongestion2 = static_cast<PhoneCallEndReason>(23);

//
// Changes that are sent together at the end. False if memory runs out.
//
class CallProgressPropertyList
{
public:
    bool Add(std::initializer_list<CallProgressProperty> properties)
    {
        try
        {
            m_list.insert(m_list.end(), properties);
        }
        catch (const std::bad_alloc&)
        {
            return false;
        }
        return true;
    }

    std::vector<CallProgressProperty>::const_iterator begin() const { return m_list.begin(); }
    std::vector<CallProgressProperty>::const_iterator end() const { return m_list.end(); }

private:
    std::vector<CallProgressProperty> m_list;
};

//
// Not a lock: only one thread may be inside at a time, and another one that comes in ends the process
//
class OneThreadAtATime
{
public:
    class Scope
    {
    public:
        explicit Scope(OneThreadAtATime &guard) : m_guard(guard) { m_guard.Enter(); }
        ~Scope() { m_guard.Leave(); }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        OneThreadAtATime &m_guard;
    };

private:
    void Enter();                               // 180047400
    void Leave();                               // 180047370

    volatile LONG m_thread = 0;
    LONG m_count = 0;
};

class CallProgressPresenter final
    : public PresenterObject<ICallProgressPresenter, ICallProgressView, ICallInfoItemListener, IListPickerEvents,
                             ICameraPickerEvents, IVideoRequestViewEvents, IRealTimeTextView, IVideoCallAgentListener,
                             IOneShotTimerEvents>
{
public:
    CallProgressPresenter();
    ~CallProgressPresenter() override;

    HRESULT Initialize(IListPicker *picker, ICameraPicker *cameraPicker, IPresenterDispatcher *dispatcher,
                       IListModel *listModel);

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;

    //
    // ICallProgressPresenter
    //
    IFACEMETHODIMP Show(ICallInfoItem *call, DWORD callCount, IVideoCallAgent *agent) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP HideCallerImage(BOOL hide) override;
    IFACEMETHODIMP SetScreenOn(BOOL on) override;
    IFACEMETHODIMP SetDeviceLock(DWORD state) override;
    IFACEMETHODIMP SetShellReady(BOOL ready) override;
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP OnPhoneNotification7() override;
    IFACEMETHODIMP_(BOOL) OnBackKey() override;
    IFACEMETHODIMP OnPowerKey() override;
    IFACEMETHODIMP OnVolumeKey() override;
    IFACEMETHODIMP SetIncomingCallVisible(BOOL visible) override;
    IFACEMETHODIMP SetCovered(BOOL covered) override;
    IFACEMETHODIMP GetLocalText(HSTRING *text) override;
    IFACEMETHODIMP Advise(ICallProgressPresenterEvents *events) override;
    IFACEMETHODIMP Unadvise(ICallProgressPresenterEvents *events) override;

    //
    // ICallProgressView
    //
    IFACEMETHODIMP GetRealTimeTextView(IRealTimeTextView **view) override;
    IFACEMETHODIMP GetRealTimeTextStateDescription(HSTRING *text) override;
    IFACEMETHODIMP GetListPickerPage(IPickerPage **page) override;
    IFACEMETHODIMP GetListModelPage(IListModelPage **page) override;
    IFACEMETHODIMP GetVideoQuestionView(IVideoRequestView **view) override;
    IFACEMETHODIMP GetCallStateDescription(HSTRING *text) override;
    IFACEMETHODIMP GetCallTransferStateDescription(HSTRING *text) override;
    IFACEMETHODIMP GetCallDuration(HSTRING *duration) override;
    IFACEMETHODIMP_(BOOL) IsCallDurationVisible() override;
    IFACEMETHODIMP GetCallIdentifier(HSTRING *text) override;
    IFACEMETHODIMP GetPhoneNumber(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsPhoneNumberVisible() override;
    IFACEMETHODIMP GetMethodDescription(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsMethodDescriptionVisible() override;
    IFACEMETHODIMP_(BOOL) IsNumberMethodSeparatorVisible() override;
    IFACEMETHODIMP GetConferenceMemberIdentifiers(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) AreConferenceMemberIdentifiersVisible() override;
    IFACEMETHODIMP GetForwardNumber(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsForwardIndicatorVisible() override;
    IFACEMETHODIMP GetAccumulatorText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsAccumulatorVisible() override;
    IFACEMETHODIMP_(BOOL) IsPasteButtonVisible() override;
    IFACEMETHODIMP GetOperatorBrandingText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsOperatorBrandingTextVisible() override;
    IFACEMETHODIMP GetReminderText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsReminderPanelVisible() override;
    IFACEMETHODIMP_(BOOL) IsCallInformationInvokeEnabled() override;
    IFACEMETHODIMP_(BOOL) IsAssistedDialingLinkVisible() override;
    IFACEMETHODIMP_(BOOL) IsEndCallButtonEnabled() override;
    IFACEMETHODIMP GetContactId(HSTRING *id) override;
    IFACEMETHODIMP_(BOOL) IsContactImageVisible() override;
    IFACEMETHODIMP_(BOOL) IsKeypadToggleButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsKeypadVisible() override;
    IFACEMETHODIMP_(BOOL) IsButtonGridVisible() override;
    IFACEMETHODIMP_(BOOL) IsSpeakerButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsSpeakerButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsSpeakerButtonSelected() override;
    IFACEMETHODIMP_(BOOL) IsMuteButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsMuteButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsMuteButtonSelected() override;
    IFACEMETHODIMP_(BOOL) IsHoldButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsHoldButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsHoldButtonSelected() override;
    IFACEMETHODIMP_(BOOL) IsConferenceButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsConferenceButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsFlashButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsFlashButtonEnabled() override;
    IFACEMETHODIMP GetVideoButtonText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsVideoButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsVideoButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextButtonSelected() override;
    IFACEMETHODIMP_(BOOL) IsBluetoothButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsBluetoothButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsBluetoothButtonSelected() override;
    IFACEMETHODIMP_(BOOL) IsAddCallButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsAddCallButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsPrivateButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsPrivateButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsDropFromConferenceButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsDropFromConferenceButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsSendButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsSendButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsSwitchCameraButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsSwitchCameraButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsDropVideoButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsDropVideoButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsVideoPanelVisible() override;
    IFACEMETHODIMP_(BOOL) CanPinVideoButtons() override;
    IFACEMETHODIMP_(BOOL) IsAddVideoButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsAddVideoButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) AreCallDetailsVisible() override;
    IFACEMETHODIMP_(BOOL) IsWaitCursorVisible() override;
    IFACEMETHODIMP_(BOOL) IsCallDimmed() override;
    IFACEMETHODIMP_(BOOL) IsOutgoingCall() override;
    IFACEMETHODIMP_(BOOL) IsVideoCall() override;
    IFACEMETHODIMP_(BOOL) AreVideoButtonsVisible() override;
    IFACEMETHODIMP_(BOOL) AreVideoButtonsPinned() override;
    IFACEMETHODIMP_(DWORD) GetOrientation() override;
    IFACEMETHODIMP_(BOOL) IsRecordButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsRecordButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsRecordButtonSelected() override;
    IFACEMETHODIMP_(BOOL) IsExplicitCallTransferButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsExplicitCallTransferButtonEnabled() override;
    IFACEMETHODIMP GetWiFiCallDisconnectErrorText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsWiFiCallDisconnectErrorTextVisible() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextCall() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextChatButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextChatButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextChatCardVisible() override;
    IFACEMETHODIMP_(BOOL) IsRosterButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsRosterButtonEnabled() override;
    IFACEMETHODIMP SetCanPaste(BOOL canPaste) override;
    IFACEMETHODIMP EndCall() override;
    IFACEMETHODIMP ToggleSpeaker() override;
    IFACEMETHODIMP ToggleMute() override;
    IFACEMETHODIMP ToggleHold() override;
    IFACEMETHODIMP StartConference() override;
    IFACEMETHODIMP Flash() override;
    IFACEMETHODIMP ToggleBluetooth() override;
    IFACEMETHODIMP AddCall() override;
    IFACEMETHODIMP ChoosePrivate() override;
    IFACEMETHODIMP ChooseDropFromConference() override;
    IFACEMETHODIMP SendWaitingTones() override;
    IFACEMETHODIMP UpgradeToVideo() override;
    IFACEMETHODIMP ToggleRealTimeText() override;
    IFACEMETHODIMP AddVideo() override;
    IFACEMETHODIMP DropVideo() override;
    IFACEMETHODIMP ToggleVideoButtonsPinned() override;
    IFACEMETHODIMP ChooseCamera() override;
    IFACEMETHODIMP ToggleVideoButtons() override;
    IFACEMETHODIMP ShowCallInformation(BOOL *done) override;
    IFACEMETHODIMP OpenPhoneSettings() override;
    IFACEMETHODIMP ToggleKeypad() override;
    IFACEMETHODIMP SendTone(WCHAR tone) override;
    IFACEMETHODIMP OnKeypadKey(WCHAR tone, BOOL isDown) override;
    IFACEMETHODIMP PasteTones(PCWSTR tones) override;
    IFACEMETHODIMP OpenAssistedDialingLink() override;
    IFACEMETHODIMP ToggleRecording() override;
    IFACEMETHODIMP TransferCall() override;
    IFACEMETHODIMP SetRealTimeTextChatCardVisible(BOOL visible) override;
    IFACEMETHODIMP ShowRoster() override;
    IFACEMETHODIMP AddEvents(ICallProgressViewEvents *events) override;
    IFACEMETHODIMP RemoveEvents(ICallProgressViewEvents *events) override;
    IFACEMETHODIMP Shutdown() override;

    //
    // IRealTimeTextView, what ICallProgressView does not have
    //
    IFACEMETHODIMP AddEvents(IRealTimeTextViewEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IRealTimeTextViewEvents *events) override;
    IFACEMETHODIMP_(BOOL) IsTextPanelEnabled() override;
    IFACEMETHODIMP_(BOOL) IsTextPanelVisible() override;
    IFACEMETHODIMP_(BOOL) IsTextInputVisible() override;
    IFACEMETHODIMP_(BOOL) IsTextInputEnabled() override;
    IFACEMETHODIMP_(BOOL) IsTextSendVisible() override;
    IFACEMETHODIMP_(BOOL) IsTextSendEnabled() override;
    IFACEMETHODIMP GetReceivedText(HSTRING *text) override;
    IFACEMETHODIMP GetAllRemoteText(HSTRING *text) override;
    IFACEMETHODIMP GetAllLocalText(HSTRING *text) override;
    IFACEMETHODIMP GetPasteLabel(HSTRING *text) override;
    IFACEMETHODIMP GetCopyLabel(HSTRING *text) override;
    IFACEMETHODIMP GetSelectAllLabel(HSTRING *text) override;
    IFACEMETHODIMP SendText(PCWSTR text, IRealTimeTextViewEvents *sender) override;

    //
    // The listeners
    //
    IFACEMETHODIMP OnCallInfoChanged(ICallInfoItem *item, CallInfoChange change) override;
    IFACEMETHODIMP OnSelected(UINT index) override;
    IFACEMETHODIMP OnVisibilityChanged() override;
    IFACEMETHODIMP OnCameraSelected(CameraChoice choice) override;
    IFACEMETHODIMP OnPropertyChanged(VideoRequestProperty property) override;
    IFACEMETHODIMP OnVideoCallChanged(VideoCallChange change) override;
    IFACEMETHODIMP OnTimer(IOneShotTimer *timer) override;

private:
    //
    // The list model has the same events as the picker. The original has a tenth interface for them.
    //
    class RosterEvents final : public IListPickerEvents
    {
    public:
        explicit RosterEvents(CallProgressPresenter *owner) : m_owner(owner) {}
        IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override { return m_owner->QueryInterface(iid, object); }
        IFACEMETHODIMP_(ULONG) AddRef() override { return m_owner->AddRef(); }
        IFACEMETHODIMP_(ULONG) Release() override { return m_owner->Release(); }
        IFACEMETHODIMP OnSelected(UINT index) override { return m_owner->OnRosterSelected(index); }
        IFACEMETHODIMP OnVisibilityChanged() override { return m_owner->OnRosterVisibilityChanged(); }

    private:
        CallProgressPresenter *m_owner;
    };

    //
    // What the picker is open for
    //
    enum class PickerUse : DWORD
    {
        ContactInformation = 0,
        Private = 1,
        DropFromConference = 2,
        Nothing = 3,
    };

    //
    // There is room for one of these in each place
    //
    enum class HoldPlace
    {
        Conference = 0,
        DropFromConference = 1,         // in video calls
        Flash = 2,
        Hold = 3,
    };
    enum class VideoPlace
    {
        Send = 0,
        Private = 1,
        DropFromConference = 2,         // in voice calls
        Video = 3,
        AddVideo = 4,
        RealTimeTextChat = 5,
    };

    enum class VideoButtonAction : DWORD
    {
        Pin = 1,                        // show them until something else happens
        Show = 2,                       // for some seconds
        Hide = 3,
        Refresh = 4,
    };

    enum class LowQuality : DWORD
    {
        None = 0,
        Warning = 1,
        DropVideo = 2,
    };

    enum class TransitionText : DWORD   // turning the call into a video call
    {
        None = 0,
        Requested = 1,
        Declined = 2,
        TimedOut = 3,
        Failed = 4,
    };

    struct CallStateInfo
    {
        PhoneCallState State;
        PhoneCallEndReason EndReason;
        PhoneCallTransferState Transfer;
        DWORD RealTimeText;
        BOOL IsEndRequested;
        BOOL IsMuted;
        BOOL IsSpeakerOn;
        LowQuality Quality;
        BOOL IsVideoInterrupted;
        TransitionText Transition;
        const Text *Name;
        BOOL IsRemotelyHeld;
    };

    //
    // CallProgressPresenter.cpp
    //
    void SetCall(ICallInfoItem *call, DWORD callCount);                         // 180042de8
    void SetAgent(IVideoCallAgent *agent);                                      // 180042fc0
    HRESULT ReadCallState();                                                    // 1800430f8
    HRESULT WriteProgressState();                                               // 180046078
    void ReadLineCapabilities();                                                // 180045c40
    HRESULT UpdateSimSettings(const SimComponentInfo &info);                    // 180045da0
    HRESULT LoadSimSettings(PCWSTR sim);                                        // 180045f80
    Microsoft::WRL::ComPtr<IVideoRequestView> GetQuestionView();
    void CloseDialog(Microsoft::WRL::ComPtr<ISystemDialog> *dialog);

    //
    // CallProgressPresenterEvents.cpp
    //
    void Notify(CallProgressProperty property);                                 // 18003c390
    void Notify(const CallProgressPropertyList &list);
    HRESULT NotifyHidden();                                                     // 18003c500
    HRESULT NotifyOrientation();                                                // 18003c6b0
    HRESULT NotifyTextSent(IRealTimeTextViewEvents *sender);                    // 18003c880
    void HandleCallChange(ICallInfoItem *item, CallInfoChange change);          // 18003d080
    bool CollectCallChange(ICallInfoItem *item, CallInfoChange change, CallProgressPropertyList *list);
    HRESULT CollectStateChange(CallProgressPropertyList *list);                 // 180043918
    HRESULT VibrateIfAnswered(ICallInfoItem *item);
    static HRESULT AddHoldPlace(CallProgressPropertyList *list);                // 180044ad0
    static HRESULT AddVideoPlace(CallProgressPropertyList *list);               // 180044d38
    void NotifyVideoPlace();                                                    // 180044e68
    static HRESULT AddKeypad(CallProgressPropertyList *list);                   // 180044f10
    HRESULT NotifyKeypad();                                                     // 180044fc8
    static HRESULT AddVideoButtons(CallProgressPropertyList *list);             // 180045090
    HRESULT NotifyVideoButtons();                                               // 180045170

    //
    // CallProgressPresenterTexts.cpp
    //
    static HRESULT DescribeCallState(const CallStateInfo &info, Text *text);    // 1800444c0
    HRESULT GetNumberText(Text *text, BOOL *isVisible);                         // 18003ca38
    BOOL HasForwardNumber();                                                    // 1800357e0
    HRESULT GetQualityText(Text *text);                                         // 180045918
    HRESULT CopyCallText(HRESULT (STDMETHODCALLTYPE ICallInfoItem::*getter)(Text *), HSTRING *text);

    //
    // CallProgressPresenterButtons.cpp
    //
    BOOL IsNotEnded();                                                          // 180043718
    BOOL IsActive();                                                            // 180043760
    BOOL IsHeld();                                                              // 1800437a8
    BOOL IsHeldOrHoldSelected();                                                // 1800437f0
    HoldPlace GetHoldPlace();                                                   // 180044960
    VideoPlace GetVideoPlace();                                                 // 180044bb0
    BOOL IsAddVideoPossible();                                                  // 180045850
    BOOL CanTurnSpeakerOnForVideo();                                            // 1800397a8
    HRESULT TurnBluetoothOn();                                                  // 18003a858
    static HRESULT GetAddCallArguments(const GUID &line, Text *arguments);      // 180045718
    HRESULT ReadUpgradeLine();                                                  // 180036ac8
    HRESULT StartRecording(DWORD hideWarning);                                  // 180046250

    //
    // CallProgressPresenterKeypad.cpp
    //
    BOOL CanShowButtons();                                                      // 180036348
    HRESULT SetKeypadClosed(BOOL closed);                                       // 180044860
    HRESULT SetKeypadAudio(BOOL on);                                            // 180044790
    HRESULT StartTone(WCHAR tone);                                              // 180044280
    HRESULT StopTone(WCHAR tone);                                               // 180044338
    HRESULT SendOneTone(WCHAR tone);                                            // 180044408
    HRESULT AppendTone(WCHAR tone);

    //
    // CallProgressPresenterConference.cpp
    //
    HRESULT ShowPicker(PickerUse use);                                          // inline in 1800392e0 and 1800394f0
    HRESULT RefreshPicker(PickerUse use);                                       // 180046770
    HRESULT HidePicker();                                                       // 180044060
    HRESULT ShowListModel();
    HRESULT RefreshListModel();                                                 // 180046938
    HRESULT HideListModel();                                                    // 1800441c0
    HRESULT HideCameraPicker();                                                 // 180044128
    HRESULT TalkPrivately(UINT index);                                          // 18003f8f8
    HRESULT DropMember(UINT index);                                             // 18003f988
    HRESULT ShowMember(UINT index);                                             // 18003fae0
    HRESULT ShowContact(const PhoneContactId &contact, PCWSTR number, const GUID &line); // 1800429e8
    HRESULT OnRosterSelected(UINT index);                                       // 18003ff90
    HRESULT OnRosterVisibilityChanged();                                        // 180040110

    //
    // CallProgressPresenterVideo.cpp
    //
    HRESULT UpdateVideoCallPresenter();                                         // 180043328
    HRESULT UpdateVideoQuestion();                                              // 180043628
    BOOL IsVideoInterrupted();                                                  // 180043890
    BOOL CanVideoButtonsHide();                                                 // 180045238
    HRESULT UpdateVideoButtons(VideoButtonAction action, CallProgressPropertyList *list = nullptr); // 180045370
    HRESULT UpdateVideoButtonsForState(PhoneCallState before, PhoneCallState now, CallProgressPropertyList *list); // 180045580
    HRESULT UpdateVideoButtonsForChange(CallInfoChange change, CallProgressPropertyList *list); // 180045668
    HRESULT UpdateLowQuality();                                                 // 18003f688
    void HandleVideoCallChange(VideoCallChange change);                         // 18003f600
    HRESULT HandleVideoQuestionChange(VideoRequestProperty property);              // 1800402d0
    HRESULT SetTransitionText(TransitionText text);                             // 18003f0f0
    HRESULT UpdateTransitionText();                                             // 18003f2e8
    HRESULT UpdateTransition();                                                 // 1800417a8
    HRESULT PlayTransitionTone();                                               // 180041628
    HRESULT OfferVideoApplications(BOOL canUseSpeaker);                         // 18003a030
    HRESULT ReportNoVideoApplication();                                         // 18003a4f0
    void TurnSpeakerOnForVideo();                                               // 18003a7e0

    //
    // CallProgressPresenterText.cpp: real-time text
    //
    HRESULT ReadRealTimeTextState();                                            // 1800465e8
    void ClearRealTimeTextState();                                              // 180046710
    HRESULT PlayRealTimeTextSound();                                            // 1800464d0
    void RememberKind();                                                        // 180046598

    //
    // CallProgressPresenterTimers.cpp
    //
    typedef Microsoft::WRL::ComPtr<IOneShotTimer> Timer;
    HRESULT StartTimer(Timer *timer, DWORD milliseconds);
    static void StopTimer(Timer *timer);
    void HandleTimer(IOneShotTimer *timer);                                     // 180040530
    HRESULT StartDismissTimer();                                                // 1800407b8
    void StopDismissTimer();                                                    // 1800409a8
    void OnDismissTimer();                                                      // 180040730
    HRESULT StartKeypadTimer();                                                 // 180040af8
    void StopKeypadTimer();                                                     // 180040c10
    HRESULT UpdateKeypadTimer();                                                // 180040d20
    HRESULT StartSpeakerTimer();                                                // 180040e68
    void StopSpeakerTimer();                                                    // 180040f88
    HRESULT StartVideoButtonsTimer();                                           // 180041158
    void StopVideoButtonsTimer();                                               // 180041288
    void OnVideoButtonsTimer();                                                 // 1800410f0
    HRESULT StartToneTimer();                                                   // 180041458
    void StopToneTimer();                                                       // 180041520
    void StopTones();                                                           // 1800415c8
    void OnToneTimer();                                                         // 1800413e0
    HRESULT StartTransitionTimer();                                             // 180041a08
    void StopTransitionTimer();                                                 // 180041ad0
    void OnTransitionTimer();                                                   // 180041980
    HRESULT StartLowQualityTimer();                                             // 180041fa8
    void StopLowQualityTimer();                                                 // 180042198
    HRESULT OnLowQualityTimer();                                                // 180041c20
    HRESULT StartTransitionTextTimer(DWORD milliseconds);                       // 1800423b8
    void StopTransitionTextTimer();                                             // 180042488
    HRESULT OnTransitionTextTimer();                                            // 1800422e0
    HRESULT UpdateDurationTimer();                                              // 180042530
    HRESULT StartDurationTimer();                                               // 180042770
    void StopDurationTimer();                                                   // 180042920
    static void CALLBACK OnDurationTimer(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer); // 180042630

    //
    // CallProgressPresenterOrientation.cpp
    //
    HRESULT StartOrientation();                                                 // 180046e00
    HRESULT StopOrientation();                                                  // 1800470a0
    void EndOrientation();                                                      // 180047220
    static void OnOrientation(void *context, DWORD orientation);                // 180046b20
    HRESULT HandleOrientation(DWORD orientation);                               // 180046c60
    BOOL IsLandscape() const;                                                   // 180047358

    RosterEvents m_rosterEvents;                                                // 0x038
    CriticalSection m_lock;                                                     // 0x060
    OneThreadAtATime m_orientationGuard;                                        // 0x088
    Microsoft::WRL::ComPtr<IPresenterDispatcher> m_dispatcher;                  // 0x090
    BOOL m_isShutDown = TRUE;                                                   // 0x098
    BOOL m_isVisible = FALSE;                                                   // 0x09c
    BOOL m_isShellReady = FALSE;                                                // 0x0a0
    BOOL m_isScreenOn = TRUE;                                                   // 0x0a4
    DWORD m_deviceLock = 2;                                                     // 0x0a8, never read
    BOOL m_hideCallerImage = FALSE;                                             // 0x0ac
    BOOL m_isSpeakerBlocked = FALSE;                                            // 0x0b0, for a second after a new call
    BOOL m_isSpeakerOn = FALSE;                                                 // 0x0b4
    BOOL m_isMuted = FALSE;                                                     // 0x0b8
    BOOL m_isHoldSelected = FALSE;                                              // 0x0bc
    BOOL m_isBluetoothOn = FALSE;                                               // 0x0c0
    Text m_accumulator;                                                         // 0x0c8, the tones so far
    BOOL m_canPaste = FALSE;                                                    // 0x0e8
    BOOL m_hadDtmfWait = FALSE;                                                 // 0x0ec, never read
    BOOL m_isIncomingCallVisible = FALSE;                                       // 0x0f0
    BOOL m_isCovered = FALSE;                                                   // 0x0f4
    BOOL m_areVideoButtonsShown = FALSE;                                        // 0x0f8
    BOOL m_areVideoButtonsPinned = FALSE;                                       // 0x0fc
    BOOL m_isKeypadClosed = TRUE;                                               // 0x100
    Microsoft::WRL::ComPtr<IVideoRequestPresenter> m_videoQuestion;            // 0x108
    Microsoft::WRL::ComPtr<IVideoCallPresenter> m_videoCall;                    // 0x110
    Microsoft::WRL::ComPtr<IVideoCallAgent> m_agent;                            // 0x118
    Microsoft::WRL::ComPtr<ICallInfoItem> m_call;                               // 0x120
    PhoneCallState m_lastState = CallStateEnded;                                // 0x128
    Microsoft::WRL::ComPtr<IListPicker> m_picker;                               // 0x130
    PickerUse m_pickerUse = PickerUse::Nothing;                                 // 0x138
    NumberList m_pickerCalls;                                                   // 0x140
    Microsoft::WRL::ComPtr<ICameraPicker> m_cameraPicker;                       // 0x158
    NumberList m_rosterCalls;                                                   // 0x160
    Microsoft::WRL::ComPtr<IListModel> m_listModel;                             // 0x178
    PTP_TIMER m_durationTimer = nullptr;                                        // 0x180
    Timer m_dismissTimer;                                                       // 0x188
    Timer m_keypadTimer;                                                        // 0x190
    Timer m_speakerTimer;                                                       // 0x198
    Timer m_videoButtonsTimer;                                                  // 0x1a0
    Timer m_toneTimer;                                                          // 0x1a8
    Timer m_transitionTimer;                                                    // 0x1b0
    Timer m_lowQualityTimer;                                                    // 0x1b8
    Timer m_transitionTextTimer;                                                // 0x1c0
    BOOL m_isKeypadKept = FALSE;                                                // 0x1c8, the keypad stays for a moment when the call is held
    int m_tonesLeft = 0;                                                        // 0x1cc
    BOOL m_isTransitionStarted = FALSE;                                         // 0x1d0
    DWORD m_lowQualityTimeout = 0;                                              // 0x1d4
    LowQuality m_lowQuality = LowQuality::None;                                 // 0x1d8
    TransitionText m_transitionText = TransitionText::None;                     // 0x1dc
    DWORD m_transitionTimeout = 0;                                              // 0x1e0
    bool m_isPhoneApiInitialized = false;                                       // 0x1e4
    std::unique_ptr<PhoneSettings> m_settings;                                  // 0x1e8
    std::unique_ptr<SimSettings> m_simSettings;                                 // 0x1f0
    Text m_simName;                                                             // 0x1f8
    HKEY m_stateKey = nullptr;                                                  // 0x218
    BOOL m_isToneKeyDown = FALSE;                                               // 0x220
    WCHAR m_heldTone = L'\0';                                                   // 0x224, never set
    DWORD m_isCallInformationBlocked = FALSE;                                   // 0x228, EnableSoftwareProximitySensorMitigation
    DWORD m_hideVoicemailNumber = FALSE;                                        // 0x22c, DisableVoicemailPhoneNumberDisplay
    Text m_upgradeLineName;                                                     // 0x230
    BOOL m_isVideoSupported = FALSE;                                            // 0x250
    BOOL m_lineCapabilityBit10 = FALSE;                                         // 0x254, never read
    Text m_localText;                                                           // 0x280
    Microsoft::WRL::ComPtr<IAudioHardwareHelper> m_audioHardware;               // 0x2c0
    HANDLE m_orientation = nullptr;                                             // 0x2c8
    BOOL m_isOrientationStarted = FALSE;                                        // 0x2d0
    BOOL m_isRealTimeTextAccepted = FALSE;                                      // 0x2d4
    DWORD m_deviceOrientation = 1;                                              // 0x2d8
    EventSinks<ICallProgressPresenterEvents> m_events;                          // 0x2e0
    EventSinks<ICallProgressViewEvents> m_viewEvents;                           // 0x2f8
    EventSinks<IRealTimeTextViewEvents> m_textEvents;                           // 0x310
    Microsoft::WRL::ComPtr<IWorkQueue> m_orientationQueue;                      // 0x328
    Microsoft::WRL::ComPtr<IWorkQueue> m_workQueue;                             // 0x330
    CriticalSection m_dialogLock;                                               // 0x338
    Microsoft::WRL::ComPtr<ISystemDialog> m_storeDialog;                        // 0x360
    Microsoft::WRL::ComPtr<ISystemDialog> m_noApplicationDialog;                // 0x368
    Microsoft::WRL::ComPtr<ISystemDialog> m_unusedDialog;                       // 0x370, never set
    Microsoft::WRL::ComPtr<IRingtonePlayer> m_soundPlayer;                         // 0x378
    bool m_isChatCardVisible = true;                                            // 0x3a0
    DWORD m_lastKind = NoKind;                                                  // 0x3a4
    Text m_realTimeTextState;                                                   // 0x3a8

    static const DWORD NoKind = 99;
};
