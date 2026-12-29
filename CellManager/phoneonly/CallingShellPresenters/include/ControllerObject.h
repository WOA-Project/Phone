/*++

Module Name:

    ControllerObject.h

Abstract:

    The class behind IController. It connects the calls of the monitor with the windows: which call is in
    the full window, in the small one or rings, what the keys do, and when the proximity sensor turns
    the screen off. Only Controller*.cpp need this file.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include <vector>
#include <wrl/client.h>
#include "Controller.h"
#include "ControllerNeeds.h"
#include "DeferredCall.h"
#include "DialogInfo.h"
#include "EventSinks.h"
#include "IncomingCallPresenter.h"
#include "IncomingSelection.h"
#include "MinimizedCallPresenter.h"
#include "PhoneApi.h"
#include "PhoneSettings.h"
#include "PresenterObject.h"
#include "ProximitySensor.h"
#include "RemindMePresenter.h"
#include "Text.h"
#include "TextReplyPresenter.h"

//
// What the shell says about the lock screen
//
enum class DeviceLock : DWORD
{
    Locked0 = 0,
    Locked1 = 1,
    NotLocked = 2,
};

//
// Which of the two calls the user can see: in the full window or in the app that blocked it
//
enum class VisibleCalls : DWORD
{
    CurrentOnly = 0,
    OtherOnly = 1,
    Both = 2,
    None = 3,
};

enum class MinimizedCallHint : DWORD
{
    None = 0,
    Expand = 1,
    Swap = 2,
    Merge = 3,
    Unlock = 4,
    SecondaryDisplay = 5,
};

//
// OnTapped and LaunchCallProgress get this number for the second display
//
const DWORD SecondaryDisplay = 2;

class Controller : public PresenterObject<IController, ICallMonitorEvents, IMinimizedCallPresenterEvents,
                                          IIncomingCallPresenterEvents, IPickerEvents, INoticePresenterEvents,
                                          ICallProgressPresenterEvents, IRingtoneManagerEvents, ICallInfoItemListener,
                                          IPhoneNotificationSink, IProximitySensorEvents, IBootDelayNotifierEvents>
{
public:
    Controller() = default;
    ~Controller();

    HRESULT Initialize(IMinimizedCallPresenter *minimized, IMinimizedCallPresenter *secondaryMinimized,
                       IIncomingCallPresenter *incoming, ITextReplyPresenter *textReply, IRemindMePresenter *remindMe,
                       INoticePresenter *notice, ICallProgressPresenter *progress, IPresenterDispatcher *dispatcher,
                       IProximitySensor *sensor);

    //
    // IController
    //
    IFACEMETHODIMP Advise(IControllerEvents *events) override;
    IFACEMETHODIMP Unadvise(IControllerEvents *events) override;
    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP_(BOOL) OnBackKey() override;
    IFACEMETHODIMP_(BOOL) OnStartKey() override;
    IFACEMETHODIMP_(BOOL) OnSearchKey() override;
    IFACEMETHODIMP_(BOOL) OnCameraKey() override;
    IFACEMETHODIMP_(BOOL) OnTaskSwitchKey() override;
    IFACEMETHODIMP_(BOOL) OnPowerKey() override;
    IFACEMETHODIMP_(BOOL) OnVolumeKey() override;
    IFACEMETHODIMP_(BOOL) OnHeadsetButton() override;
    IFACEMETHODIMP_(BOOL) OnHeadsetButtonHeld() override;
    IFACEMETHODIMP OnDeviceClosed() override;
    IFACEMETHODIMP SetHideReason1(BOOL hide) override;
    IFACEMETHODIMP SetHideReason2(BOOL hide) override;
    IFACEMETHODIMP SetHideReason3(BOOL hide) override;
    IFACEMETHODIMP SetHideReason4(BOOL hide) override;
    IFACEMETHODIMP SetProgressBlocked(BOOL blocked) override;
    IFACEMETHODIMP SetCovered1(BOOL covered) override;
    IFACEMETHODIMP SetCovered2(BOOL covered) override;
    IFACEMETHODIMP SetVisibleApp(PCWSTR application) override;
    IFACEMETHODIMP SetVisibleApps(const std::vector<PCWSTR> *applications) override;
    IFACEMETHODIMP SetSecondaryVisibleApp(PCWSTR application) override;
    IFACEMETHODIMP SetSecondaryVisibleApps(const std::vector<PCWSTR> *applications) override;
    IFACEMETHODIMP SetSecondaryDisplay(BOOL connected) override;
    IFACEMETHODIMP HideWindows() override;
    IFACEMETHODIMP RefreshEmergencyCallbackMode() override;
    IFACEMETHODIMP_(BOOL) IsMinimizedOrNoticeVisible() override;
    IFACEMETHODIMP_(BOOL) IsMinimizedVisible() override;
    IFACEMETHODIMP_(BOOL) IsSecondaryMinimizedVisible() override;
    IFACEMETHODIMP_(BOOL) IsIncomingCallVisible() override;
    IFACEMETHODIMP_(BOOL) IsAnyCallVisible() override;
    IFACEMETHODIMP_(BOOL) IsMinimizedOrProgressVisible() override;
    IFACEMETHODIMP_(BOOL) IsNoticeVisible() override;
    IFACEMETHODIMP_(BOOL) IsAnyCallVisible2() override;
    IFACEMETHODIMP_(BOOL) IsAnyCallVisible3() override;
    IFACEMETHODIMP_(BOOL) HasCalls() override;
    IFACEMETHODIMP_(BOOL) IsFullScreenCallVisible() override;
    IFACEMETHODIMP_(BOOL) IsFullScreenCallVisible2() override;
    IFACEMETHODIMP_(BOOL) ShouldKeepScreenOn() override;
    IFACEMETHODIMP_(DWORD) GetLineOfVisibleCall() override;
    IFACEMETHODIMP_(DWORD) GetProgressOrientation() override;
    IFACEMETHODIMP_(BOOL) IsInitialized() override;
    IFACEMETHODIMP HideCallerImage(BOOL hide) override;
    IFACEMETHODIMP SetLanguage(LCID language, BOOL isEastAsian) override;

    //
    // The windows, the monitor and the others call these
    //
    IFACEMETHODIMP OnCallsChanged() override;
    IFACEMETHODIMP OnTapped(MinimizedCallAction action, DWORD display) override;
    IFACEMETHODIMP OnVisibilityChanged(BOOL visible) override;
    IFACEMETHODIMP OnAction(IncomingCallAction action, DWORD route) override;
    IFACEMETHODIMP OnSelected(PCWSTR text) override;
    IFACEMETHODIMP OnCustom() override;
    IFACEMETHODIMP OnHidden() override;
    IFACEMETHODIMP OnNoticeTapped() override;
    IFACEMETHODIMP OnNoticeHidden() override;
    IFACEMETHODIMP OnProgressHidden() override;
    IFACEMETHODIMP OnOrientationChanged(DWORD orientation) override;
    IFACEMETHODIMP OnRingingStarted(ICallInfoItem *call) override;
    IFACEMETHODIMP OnCallInfoChanged(ICallInfoItem *call, CallInfoChange change) override;
    IFACEMETHODIMP OnPhoneChange(const PhoneNotifyData *data) override;
    IFACEMETHODIMP OnReadingChanged(IProximitySensor *sensor) override;
    IFACEMETHODIMP OnBootDelayOver() override;

private:
    typedef Microsoft::WRL::ComPtr<ICallInfoItem> CallPointer;
    typedef std::vector<std::wstring> ApplicationList;

    //
    // Controller.cpp
    //
    HRESULT Start();
    HRESULT CreateMonitor(IPresenterDispatcher *dispatcher);
    HRESULT CreateStates();
    void Notify(ControllerEvent event);

    //
    // ControllerCommands.cpp
    //
    BOOL IsAudioOnExternalDevice();
    HRESULT EndAllCalls();
    void UpdateHideReasons();
    static void CopyApplications(const std::vector<PCWSTR> *applications, ApplicationList *copy);
    BOOL IsHandsetInUse();

    //
    // ControllerCalls.cpp
    //
    HRESULT HandleCallsChanged();
    BOOL ShouldShowCall(ICallInfoItem *call, ICallInfoItem *oldCurrent, ICallInfoItem *oldFirstIncoming,
                        ICallInfoItem *oldSecondIncoming, DWORD count, BOOL countChanged);
    HRESULT UpdateIncomingCalls(ICallInfoItem *first, ICallInfoItem *second, ICallInfoItem *current, BOOL countChanged);
    HRESULT SetIncomingCalls(ICallInfoItem *first, ICallInfoItem *second, ICallInfoItem *current);
    HRESULT SetCurrentCall(ICallInfoItem *call);
    HRESULT HandleCallInfoChanged(ICallInfoItem *call, CallInfoChange change);
    HRESULT HandleIncomingChange(CallInfoChange change);
    HRESULT HandleCurrentChange(CallInfoChange change);
    HRESULT HandleMinimizedChange(CallInfoChange change);
    HRESULT UpdateOtherVideoCall();

    //
    // ControllerIncoming.cpp
    //
    HRESULT StartRinging(ICallInfoItem *call, ICallInfoItem *current);
    HRESULT StartRingtone(ICallInfoItem *call, ICallInfoItem *current);
    HRESULT CreateRingtone(ICallInfoItem *call, ICallInfoItem *current);
    HRESULT StopRinging();
    HRESULT HandleRingingStarted(ICallInfoItem *call);
    HRESULT ShowIncoming(ICallInfoItem *call, BOOL isUpdate);
    HRESULT RefreshIncoming();
    HRESULT HideIncoming();
    HRESULT IgnoreIncoming();
    HRESULT FillIncomingInfo(ICallInfoItem *call, IncomingCallInfo *info);
    BOOL AreActionsEnabled();
    BOOL HasOtherVideoCall(ICallInfoItem *call);
    static bool IsRecordedVideoCall(ICallInfoItem *call);
    HRESULT UnlockForCall();
    HRESULT ShowTextReplies();
    HRESULT ShowReminderTimes();
    bool InRoster(ICallInfoItem *call);
    bool Showing(ICallInfoItem *call, ULONGLONG version);
    HRESULT RetirePickers();
    HRESULT CompletePicker(PCWSTR text, bool custom);
    HRESULT SendReply(ICallInfoItem *call, ULONGLONG version, PCWSTR text);
    HRESULT WriteOwnReply(ICallInfoItem *call, ULONGLONG version);
    HRESULT RemindMe(ICallInfoItem *call, ULONGLONG version, PCWSTR time);

    //
    // ControllerMinimized.cpp
    //
    HRESULT LaunchCallProgress(ICallInfoItem *call, BOOL force, DWORD display);
    HRESULT LaunchBlockingApp(ICallInfoItem *call);
    BOOL IsCallVisible(ICallInfoItem *call, DWORD display);
    BOOL IsBlockedCallVisible(ICallInfoItem *call, const ApplicationList &applications);
    void MoveBlockingApp(ICallInfoItem *call, DWORD display);
    VisibleCalls GetVisibleCalls(ICallInfoItem *current, ICallInfoItem *other);
    HRESULT ChooseMinimizedCall(ICallInfoItem **call, MinimizedCallHint *hint, MinimizedCallAction *action);
    MinimizedCallHint GetExpandHint(ICallInfoItem *call);
    BOOL IsDeviceLocked();
    HRESULT UpdateMinimized();
    HRESULT UpdateSecondaryMinimized();
    HRESULT FillMinimizedInfo(ICallInfoItem *call, MinimizedCallHint hint, MinimizedCallInfo *info);
    HRESULT GetStateText(ICallInfoItem *call, Text *text);
    HRESULT GetHintText(MinimizedCallHint hint, Text *text);
    HRESULT UpdateUpgradeNotice();
    HRESULT UpdateForegroundLine();

    //
    // ControllerSystem.cpp
    //
    void HandlePhoneChange(const PhoneNotifyData &data);
    void HandlePhoneChange7();
    void UpdateLines();
    void UpdateLineService(const GUID &line);
    HRESULT ShowNetworkAlert();
    static void OnShellReady(void *context);
    static void OnDeviceLock(void *context, DWORD flags);
    static void OnScreen(void *context, BOOL on);
    HRESULT HandleShellReady();
    void HandleDeviceLock(DeviceLock state);
    void HandleScreen(BOOL on);
    void TurnScreenOn();
    void TurnScreenOff();
    BOOL IsCameraInUse();
    void UpdateScreenState();
    void UpdateCovered();
    void CheckCamera(ICallInfoItem *call);
    HRESULT UpdateProximity();
    void SetScreenOffOnObscurity(BOOL enable);
    BOOL IsProximityNeeded();
    void UpdateSpeakerByProximity();
    HRESULT AdviseSensor();
    HRESULT UnadviseSensor();

    //
    // The numbers are the offsets of the original. Nothing sets the first one.
    //
    BOOL m_startAtOnce = FALSE;                                             // 0x008
    DeviceLock m_deviceLock = DeviceLock::NotLocked;                        // 0x078
    BOOL m_isScreenOn = TRUE;                                               // 0x07c
    BOOL m_isProximityOn = FALSE;                                           // 0x080
    BOOL m_isSpeakerByProximity = FALSE;                                    // 0x084
    BOOL m_wasScreenOnBeforeCall = TRUE;                                    // 0x088
    Microsoft::WRL::ComPtr<ICallMonitor> m_monitor;                         // 0x090
    Microsoft::WRL::ComPtr<IMinimizedCallPresenter> m_minimized;            // 0x098
    Microsoft::WRL::ComPtr<IMinimizedCallPresenter> m_secondaryMinimized;   // 0x0a0
    Microsoft::WRL::ComPtr<IIncomingCallPresenter> m_incoming;              // 0x0a8
    Microsoft::WRL::ComPtr<ITextReplyPresenter> m_textReply;                // 0x0b0
    Microsoft::WRL::ComPtr<IRemindMePresenter> m_remindMe;                  // 0x0b8
    Microsoft::WRL::ComPtr<INoticePresenter> m_notice;                      // 0x0c0
    Microsoft::WRL::ComPtr<ICallProgressPresenter> m_progress;              // 0x0c8
    CallPointer m_minimizedCall;                                            // 0x0d0
    CallPointer m_firstIncoming;                                            // 0x0d8
    CallPointer m_secondIncoming;                                           // 0x0e0
    CallPointer m_shownIncoming;                                            // 0x0e8, the one in the window
    CallPointer m_current;                                                  // 0x0f0
    CallPointer m_other;                                                    // 0x0f8
    Microsoft::WRL::ComPtr<IRingtoneManager> m_ringtoneManager;             // 0x100
    CallPointer m_callForTextReply;                                         // 0x108
    CallPointer m_callForReminder;                                          // 0x110
    std::unique_ptr<ShellSettings> m_shellSettings;                         // 0x118
    std::unique_ptr<PhoneSettings> m_phoneSettings;                         // 0x120
    std::unique_ptr<TestSettings> m_testSettings;                           // 0x128
    VisibleCalls m_visibleCalls = VisibleCalls::None;                       // 0x130
    Microsoft::WRL::ComPtr<IShellStates> m_shellStates;                     // 0x138
    CriticalSection m_lock;                                                 // 0x140
    Microsoft::WRL::ComPtr<IPresenterDispatcher> m_dispatcher;              // 0x168
    BOOL m_isShutDown = TRUE;                                               // 0x170
    BOOL m_isInitialized = FALSE;                                           // 0x174
    ApplicationList m_visibleApplications;                                  // 0x178
    ApplicationList m_secondaryApplications;                                // 0x190
    BOOL m_hasSecondaryDisplay = FALSE;                                     // 0x1a8
    BOOL m_isShellReady = FALSE;                                            // 0x1ac
    DWORD m_callCount = 0;                                                  // 0x1b0, without the ringing ones
    DWORD m_screenChangesByProximity = 0;                                   // 0x1b4, only for a report
    BOOL m_mayShowProgress = TRUE;                                          // 0x1b8
    BOOL m_hideReasons[4] = {};                                             // 0x1bc
    BOOL m_isProgressBlocked = FALSE;                                       // 0x1cc
    BOOL m_isCovered1 = FALSE;                                              // 0x1d0
    BOOL m_isCovered2 = FALSE;                                              // 0x1d4
    BOOL m_isProgressHiddenByReason = FALSE;                                // 0x1d8
    DWORD m_orientation = 0;                                                // 0x1dc
    BOOL m_hasSeveralLines = FALSE;                                         // 0x1e0
    BOOL m_isVideoRequestShown = FALSE;                                     // 0x1e4
    BOOL m_hasOtherVideoCall = FALSE;                                       // 0x1e8
    BOOL m_isTechnology4 = FALSE;                                           // 0x1ec
    BOOL m_isWaitingForCamera = FALSE;                                      // 0x1f0
    DWORD m_displayOfTap = 0;                                               // 0x1f4
    bool m_uninitializePhoneApi = false;                                    // 0x1f8, nothing sets it
    Microsoft::WRL::ComPtr<IPhoneNotificationHelper> m_notifications;       // 0x200
    Microsoft::WRL::ComPtr<ISystemDialog> m_networkAlert;                   // 0x208
    EventSinks<IControllerEvents> m_sinks;                                  // 0x210
    Microsoft::WRL::ComPtr<IProximitySensor> m_sensor;                      // 0x228
    BOOL m_isSensorAdvised = FALSE;                                         // 0x230
    Microsoft::WRL::ComPtr<IBootDelayNotifier> m_bootDelay;                 // 0x238
    bool m_isUpdatingCalls = false;                                         // 0x240
    ULONGLONG m_pickerVersion = 0;
    bool m_selecting = false;
    Calling::ReplyTarget m_replyTarget;
};
