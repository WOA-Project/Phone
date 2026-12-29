/*++

Module Name:

    IncomingCallPresenterObject.h

Abstract:

    The class of the incoming call window. Its code is in IncomingCallPresenter.cpp (what the controller
    calls), IncomingCallPage.cpp (what the page calls) and IncomingCallChanges.cpp (which properties are
    different).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <memory>
#include <wrl/client.h>
#include <wrl/implements.h>
#include "DeferredCall.h"
#include "EventSinks.h"
#include "IncomingCallPresenter.h"
#include "OneShotTimer.h"
#include "PhoneSettings.h"
#include "StoreNeeds.h"
#include "Text.h"

//
// The timer events have an id in this object
//
struct __declspec(uuid("03d89e50-4c2e-49ae-a212-0694e4a6a0e5")) __declspec(novtable) IIncomingCallTimerEvents
    : IOneShotTimerEvents
{
};

//
// The properties of the page at one moment
//
struct IncomingCallSnapshot                                             // 18000dcc8
{
    BOOL Visible = FALSE;
    BOOL Preparing = FALSE;
    Text CallerDisplayName;
    Text PhoneNumber;
    BOOL PhoneNumberVisible = FALSE;
    Text MethodDescription;
    BOOL MethodDescriptionVisible = FALSE;
    BOOL NumberMethodSeparatorVisible = FALSE;
    PhoneContactId PersonContact = {};
    BOOL CallerImageVisible = FALSE;
    Text OperatorBrandingText;
    BOOL OperatorBrandingTextVisible = FALSE;
    Text OperatorBrandingImage;
    BOOL OperatorBrandingImageVisible = FALSE;
    Text ForwardNumber;
    BOOL ForwardIndicatorVisible = FALSE;
    Text AlertMessage;
    BOOL AlertMessageVisible = FALSE;
    Text CallDetails;
    BOOL CallDetailsVisible = FALSE;
    Text CallerLocation;
    BOOL CallerLocationVisible = FALSE;
    Text CallerCategoryDescription;
    BOOL CallerCategoryDescriptionVisible = FALSE;
    Text ReminderText;
    BOOL ReminderPanelVisible = FALSE;
    Text AnswerButtonText;
    Text SmallAnswerButtonText;
    BOOL AnswerButtonEnabled = TRUE;
    BOOL DropAndAnswerButtonVisible = FALSE;
    BOOL AnswerWithVideoButtonVisible = FALSE;
    BOOL TextReplyButtonVisible = FALSE;
    BOOL RemindMeButtonVisible = FALSE;
    BOOL Locked = FALSE;
    BOOL ButtonBarEnabled = FALSE;
    BOOL AnswerWithRealTimeTextVisible = FALSE;
    BOOL VideoCall = FALSE;
};

enum class CallerWording : DWORD
{
    EastAsian = 1,
    Normal = 2,
};

class IncomingCallPresenter : public Microsoft::WRL::RuntimeClass<
                                  Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IIncomingCallPresenter,
                                  IIncomingCallPage, IIncomingCallTimerEvents>
{
public:
    ~IncomingCallPresenter();

    HRESULT RuntimeClassInitialize(IPresenterDispatcher *dispatcher, IPickerPage *textReplyPicker,
                                   IPickerPage *remindMePicker);

    //
    // IIncomingCallPresenter
    //
    IFACEMETHODIMP Show(const IncomingCallInfo *info, BOOL isUpdate, IVideoCallAgent *videoCallAgent) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP SetWindowActive(BOOL active) override;
    IFACEMETHODIMP SetLockState(DWORD state) override;
    IFACEMETHODIMP SetAlertMessage(PCWSTR message) override;
    IFACEMETHODIMP HideCallerImage(BOOL hide) override;
    IFACEMETHODIMP SetLanguage(LCID language, BOOL isEastAsian) override;
    IFACEMETHODIMP_(BOOL) IsShown() override;
    IFACEMETHODIMP AddEvents(IIncomingCallPresenterEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IIncomingCallPresenterEvents *events) override;

    //
    // IIncomingCallPage
    //
    IFACEMETHODIMP GetTextReplyPicker(IPickerPage **picker) override;
    IFACEMETHODIMP GetRemindMePicker(IPickerPage **picker) override;
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP_(BOOL) IsPreparing() override;
    IFACEMETHODIMP GetCallerDisplayName(HSTRING *text) override;
    IFACEMETHODIMP GetPhoneNumber(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsPhoneNumberVisible() override;
    IFACEMETHODIMP GetMethodDescription(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsMethodDescriptionVisible() override;
    IFACEMETHODIMP_(BOOL) IsNumberMethodSeparatorVisible() override;
    IFACEMETHODIMP GetPersonContact(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsCallerImageVisible() override;
    IFACEMETHODIMP GetOperatorBrandingText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsOperatorBrandingTextVisible() override;
    IFACEMETHODIMP GetOperatorBrandingImage(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsOperatorBrandingImageVisible() override;
    IFACEMETHODIMP GetForwardNumber(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsForwardIndicatorVisible() override;
    IFACEMETHODIMP GetAlertMessage(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsAlertMessageVisible() override;
    IFACEMETHODIMP GetCallDetails(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsCallDetailsVisible() override;
    IFACEMETHODIMP GetCallerLocation(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsCallerLocationVisible() override;
    IFACEMETHODIMP GetCallerCategoryDescription(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsCallerCategoryDescriptionVisible() override;
    IFACEMETHODIMP_(BOOL) IsVideoCallCameraInUseVisible() override;
    IFACEMETHODIMP GetReminderText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsReminderPanelVisible() override;
    IFACEMETHODIMP GetAnswerButtonText(HSTRING *text) override;
    IFACEMETHODIMP GetSmallAnswerButtonText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsAnswerButtonEnabled() override;
    IFACEMETHODIMP_(BOOL) IsAnswerWithRealTimeTextVisible() override;
    IFACEMETHODIMP_(BOOL) IsSmallAnswerButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsDropAndAnswerButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsRemindMeButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsAnswerWithVideoButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsTextReplyButtonVisible() override;
    IFACEMETHODIMP_(BOOL) IsVideoCall() override;
    IFACEMETHODIMP_(BOOL) IsRealTimeTextCall() override;
    IFACEMETHODIMP_(BOOL) IsLocked() override;
    IFACEMETHODIMP SetUnlocked(BOOL unlocked) override;
    IFACEMETHODIMP_(BOOL) IsButtonBarEnabled() override;
    IFACEMETHODIMP RaisePageRequest() override;
    IFACEMETHODIMP PerformAction(IncomingCallAction action, DWORD kind) override;
    IFACEMETHODIMP AddEvents(IIncomingCallPageEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IIncomingCallPageEvents *events) override;
    IFACEMETHODIMP Shutdown() override;

    //
    // IIncomingCallTimerEvents, on the thread of the timer
    //
    IFACEMETHODIMP OnTimer(IOneShotTimer *timer) override;

private:
    HRESULT CreateTimer(DWORD milliseconds);
    HRESULT StartTimer();
    void StopTimer();
    void OnTimerExpired(IOneShotTimer *timer);
    void ShowPreparedCall();

    HRESULT TakeInfo(const IncomingCallInfo *info);
    DWORD GetRealTimeTextSetting();
    HRESULT GetNumberText(Text *text, BOOL *isVisible);
    HRESULT GetTextOf(const Text &text, HSTRING *result);
    BOOL HasText(const Text &text);

    HRESULT TakeSnapshot(IncomingCallSnapshot *snapshot);
    HRESULT NotifyChanges(const IncomingCallSnapshot &before, const IncomingCallSnapshot &after);
    HRESULT NotifyPage(IncomingCallProperty property);
    HRESULT NotifyVisibility();
    HRESULT NotifyAction(IncomingCallAction action, DWORD kind);

    CriticalSection m_lock;                                             // 0x028
    Microsoft::WRL::ComPtr<IPresenterDispatcher> m_dispatcher;          // 0x050
    BOOL m_isShutDown = TRUE;                                           // 0x058
    BOOL m_isVisible = FALSE;                                           // 0x05c
    BOOL m_isPreparing = FALSE;                                         // 0x060, the timer runs
    Text m_name;                                                        // 0x068
    Text m_number;                                                      // 0x088
    Text m_hiddenCallerText;                                            // 0x0a8
    BOOL m_isUnknownCaller = FALSE;                                     // 0x0c8
    BOOL m_isBlocked = FALSE;                                           // 0x0cc
    BOOL m_isVideoCall = FALSE;                                         // 0x0d0
    Text m_numberLabel;                                                 // 0x0d8
    PhoneContactId m_contact = {};                                      // 0x0f8
    Text m_operatorText;                                                // 0x108
    Text m_operatorImage;                                               // 0x128
    Text m_forwardedFrom;                                               // 0x148
    BOOL m_isForwarded = FALSE;                                         // 0x168
    Text m_alertMessage;                                                // 0x170
    Text m_numberLocation;                                              // 0x190
    BOOL m_isUnlocked = TRUE;                                           // 0x1b0, by the page
    Text m_callDetails;                                                 // 0x1b8
    Text m_callerLocation;                                              // 0x1d8
    Text m_categoryDescription;                                         // 0x1f8
    BOOL m_hasReminder = FALSE;                                         // 0x218, never read
    Text m_reminderText;                                                // 0x220
    BOOL m_canAnswer = TRUE;                                            // 0x240
    BOOL m_isRealTimeTextCall = FALSE;                                  // 0x244
    BOOL m_canDropAndAnswer = FALSE;                                    // 0x248
    BOOL m_canAnswerWithVideo = FALSE;                                  // 0x24c
    BOOL m_canReplyWithText = FALSE;                                    // 0x250
    BOOL m_isCameraInUse = FALSE;                                       // 0x254
    BOOL m_isWindowActive = TRUE;                                       // 0x258
    DWORD m_lockState = NotLocked;                                      // 0x25c
    CallerWording m_wording = CallerWording::Normal;                    // 0x260
    BOOL m_isImageHidden = FALSE;                                       // 0x264
    Microsoft::WRL::ComPtr<IOneShotTimer> m_timer;                      // 0x268
    EventSinks<IIncomingCallPresenterEvents> m_events;                  // 0x270
    EventSinks<IIncomingCallPageEvents> m_pageEvents;                   // 0x288
    Microsoft::WRL::ComPtr<IVideoCallPresenter> m_videoCall;            // 0x2a0
    Microsoft::WRL::ComPtr<IPickerPage> m_textReplyPicker;              // 0x2a8
    Microsoft::WRL::ComPtr<IPickerPage> m_remindMePicker;               // 0x2b0
    std::unique_ptr<PhoneSettings> m_settings;                          // 0x2b8

    static const DWORD NotLocked = 2;
};
