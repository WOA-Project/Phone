/*++

Module Name:

    Controller.h

Abstract:

    The controller keeps the parts of the call window together: it follows the calls of the monitor,
    decides which of them is shown where, and answers the buttons of the presenters and of the phone.

    This header has the interface the page and the shell use, and the ones through which the
    controller hears from the other parts. ControllerObject.h has the class itself.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <vector>
#include "CallInfoItem.h"
#include "PhoneApi.h"

struct ICallMonitor;                    // slice 5
struct IIncomingCallPresenter;          // slice 1
struct ITextReplyPresenter;             // slice 1
struct IRemindMePresenter;              // slice 1
struct IPresenterDispatcher;            // DeferredCall.h
struct ICallProgressPresenter;          // slice 3
struct INoticePresenter;                // slice 4, made by 18004a658
struct IMinimizedCallPresenter;         // MinimizedCallPresenter.h
struct IProximitySensor;                // ProximitySensor.h

//
// What the controller tells the ones that called IController::Advise
//
enum class ControllerEvent : DWORD
{
    MinimizedCallChanged = 0,           // sent together with 1
    MinimizedCallStateChanged = 1,
    SecondaryMinimizedCallChanged = 2,
    StateChanged = 3,
    CameraNeeded = 4,                   // a video call without camera while the device is locked
    EmergencyCallNumberChanged = 5,     // new service information of the lines
    TurnScreenOn = 6,
    TurnScreenOff = 7,
    Initialized = 8,
    EnableScreenOffOnObscurity = 9,
    DisableScreenOffOnObscurity = 10,
    CallAdded = 11,
    CallRemoved = 12,
};

struct IControllerEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnControllerEvent(ControllerEvent event) = 0;                     //  3
};

//
// Object 18002e398, table 18007a170. The object answers for this interface id only, also through the
// eleven interfaces below.
//
struct __declspec(uuid("ef0840e3-2713-4146-a84a-34bcad966efb")) __declspec(novtable) IController : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Advise(IControllerEvents *events) = 0;                            //  3  180022a00
    virtual HRESULT STDMETHODCALLTYPE Unadvise(IControllerEvents *events) = 0;                          //  4  180022b10
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                                   //  5  180022d90

    //
    // Keys and gestures. The answer says if the call window used the key.
    //
    virtual BOOL STDMETHODCALLTYPE OnBackKey() = 0;                                                     //  6  1800231d0
    virtual BOOL STDMETHODCALLTYPE OnStartKey() = 0;                                                    //  7  180023360
    virtual BOOL STDMETHODCALLTYPE OnSearchKey() = 0;                                                   //  8  180023360
    virtual BOOL STDMETHODCALLTYPE OnCameraKey() = 0;                                                   //  9  180023360
    virtual BOOL STDMETHODCALLTYPE OnTaskSwitchKey() = 0;                                               // 10  180023360
    virtual BOOL STDMETHODCALLTYPE OnPowerKey() = 0;                                                    // 11  180023370
    virtual BOOL STDMETHODCALLTYPE OnVolumeKey() = 0;                                                   // 12  180023440
    virtual BOOL STDMETHODCALLTYPE OnHeadsetButton() = 0;                                               // 13  180023510
    virtual BOOL STDMETHODCALLTYPE OnHeadsetButtonHeld() = 0;                                           // 14  180023670
    virtual HRESULT STDMETHODCALLTYPE OnDeviceClosed() = 0;                                             // 15  180023730

    //
    // Reasons to hide the call progress window. It comes back when none is left.
    //
    virtual HRESULT STDMETHODCALLTYPE SetHideReason1(BOOL hide) = 0;                                    // 16  180023b50
    virtual HRESULT STDMETHODCALLTYPE SetHideReason2(BOOL hide) = 0;                                    // 17  180023bb0
    virtual HRESULT STDMETHODCALLTYPE SetHideReason3(BOOL hide) = 0;                                    // 18  180023c10
    virtual HRESULT STDMETHODCALLTYPE SetHideReason4(BOOL hide) = 0;                                    // 19  180023c70
    virtual HRESULT STDMETHODCALLTYPE SetProgressBlocked(BOOL blocked) = 0;                             // 20  180023cd0
    virtual HRESULT STDMETHODCALLTYPE SetCovered1(BOOL covered) = 0;                                    // 21  180023e00
    virtual HRESULT STDMETHODCALLTYPE SetCovered2(BOOL covered) = 0;                                    // 22  180023e60

    //
    // The apps in the foreground, by application user model id
    //
    virtual HRESULT STDMETHODCALLTYPE SetVisibleApp(PCWSTR application) = 0;                            // 23  1800241e0
    virtual HRESULT STDMETHODCALLTYPE SetVisibleApps(const std::vector<PCWSTR> *applications) = 0;      // 24  180024380
    virtual HRESULT STDMETHODCALLTYPE SetSecondaryVisibleApp(PCWSTR application) = 0;                   // 25  180024400
    virtual HRESULT STDMETHODCALLTYPE SetSecondaryVisibleApps(const std::vector<PCWSTR> *applications) = 0; // 26  1800245a0
    virtual HRESULT STDMETHODCALLTYPE SetSecondaryDisplay(BOOL connected) = 0;                          // 27  180024620
    virtual HRESULT STDMETHODCALLTYPE HideWindows() = 0;                                                // 28  180024690
    virtual HRESULT STDMETHODCALLTYPE RefreshEmergencyCallbackMode() = 0;                               // 29  180024760

    virtual BOOL STDMETHODCALLTYPE IsMinimizedOrNoticeVisible() = 0;                                    // 30  180024780
    virtual BOOL STDMETHODCALLTYPE IsMinimizedVisible() = 0;                                            // 31  180024840
    virtual BOOL STDMETHODCALLTYPE IsSecondaryMinimizedVisible() = 0;                                   // 32  1800248c0
    virtual BOOL STDMETHODCALLTYPE IsIncomingCallVisible() = 0;                                         // 33  180024940
    virtual BOOL STDMETHODCALLTYPE IsAnyCallVisible() = 0;                                              // 34  1800249e0
    virtual BOOL STDMETHODCALLTYPE IsMinimizedOrProgressVisible() = 0;                                  // 35  180024ac0
    virtual BOOL STDMETHODCALLTYPE IsNoticeVisible() = 0;                                               // 36  180024b80
    virtual BOOL STDMETHODCALLTYPE IsAnyCallVisible2() = 0;                                             // 37  1800249e0
    virtual BOOL STDMETHODCALLTYPE IsAnyCallVisible3() = 0;                                             // 38  1800249e0
    virtual BOOL STDMETHODCALLTYPE HasCalls() = 0;                                                      // 39  180024c00
    virtual BOOL STDMETHODCALLTYPE IsFullScreenCallVisible() = 0;                                       // 40  180024c70
    virtual BOOL STDMETHODCALLTYPE IsFullScreenCallVisible2() = 0;                                      // 41  180024c70
    virtual BOOL STDMETHODCALLTYPE ShouldKeepScreenOn() = 0;                                            // 42  180024d30

    virtual DWORD STDMETHODCALLTYPE GetLineOfVisibleCall() = 0;                                         // 43  180024f40
    virtual DWORD STDMETHODCALLTYPE GetProgressOrientation() = 0;                                       // 44  180025050
    virtual BOOL STDMETHODCALLTYPE IsInitialized() = 0;                                                 // 45  1800250b0
    virtual HRESULT STDMETHODCALLTYPE HideCallerImage(BOOL hide) = 0;                                   // 46  1800250c0
    virtual HRESULT STDMETHODCALLTYPE SetLanguage(LCID language, BOOL isEastAsian) = 0;                 // 47  180025170
};

//
// 180021458, called by the store
//
HRESULT CreateController(IMinimizedCallPresenter *minimized, IMinimizedCallPresenter *secondaryMinimized,
                         IIncomingCallPresenter *incoming, ITextReplyPresenter *textReply, IRemindMePresenter *remindMe,
                         INoticePresenter *notice, ICallProgressPresenter *progress, IPresenterDispatcher *dispatcher,
                         IProximitySensor *sensor, IController **controller);

//
// The interfaces the other parts call the controller through. They have no id of their own.
//

//
// Object offset 0x10, table 18007a360. Given to ICallMonitor slot 4.
//
struct __declspec(novtable) ICallMonitorEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnCallsChanged() = 0;                                             //  3  180025200
};

//
// Offset 0x18, table 180079c38. Given to IMinimizedCallPresenter slot 8.
//
enum class MinimizedCallAction : DWORD
{
    Merge = 0,
    None = 1,
    ShowProgress = 2,
    Swap = 3,
    ResumeCurrent = 4,
    ResumeOther = 5,
    ShowIncoming = 6,
};

struct __declspec(novtable) IMinimizedCallPresenterEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnTapped(MinimizedCallAction action, DWORD display) = 0;          //  3  180026230
};

//
// Offset 0x20, table 180079da8. Given to IIncomingCallPresenter slot 11.
//
enum class IncomingCallAction : DWORD
{
    Answer = 0,
    Ignore = 1,
    EndActiveAndAnswer = 2,
    AnswerWithVideo = 3,
    AnswerWithRealTimeText = AnswerWithVideo,   // the old name, slice 1 still uses it
    IgnoreWithText = 4,
    IgnoreWithReminder = 5,
    AnswerRealTimeText = 6,
    AnswerAndRequestRealTimeText = 7,
};

struct __declspec(novtable) IIncomingCallPresenterEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnVisibilityChanged(BOOL visible) = 0;                            //  3  180026550

    //
    // route: where the sound goes, for ICallInfoItem::Answer (2: the Bluetooth headset)
    //
    virtual HRESULT STDMETHODCALLTYPE OnAction(IncomingCallAction action, DWORD route) = 0;             //  4  180026650
};

//
// Offset 0x28, table 180079be0. Given to slot 6 of ITextReplyPresenter and IRemindMePresenter.
//
struct __declspec(novtable) IPickerEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSelected(PCWSTR text) = 0;                                      //  3  180027140
    virtual HRESULT STDMETHODCALLTYPE OnCustom() = 0;                                                   //  4  180027220
    virtual HRESULT STDMETHODCALLTYPE OnHidden() = 0;                                                   //  5  180027a70
};

//
// Offset 0x30, table 180079eb0. Given to INoticePresenter slot 6.
//
struct __declspec(novtable) INoticePresenterEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnNoticeTapped() = 0;                                             //  3  180027bf0
    virtual HRESULT STDMETHODCALLTYPE OnNoticeHidden() = 0;                                             //  4  180027c90
};

//
// Offset 0x38, table 180079c10. Given to ICallProgressPresenter slot 17.
//
struct __declspec(novtable) ICallProgressPresenterEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnProgressHidden() = 0;                                           //  3  180027ce0
    virtual HRESULT STDMETHODCALLTYPE OnOrientationChanged(DWORD orientation) = 0;                      //  4  180027db0
};

//
// Offset 0x40, table 18007a148. Given to the ringtone manager, slots 4 and 5.
//
struct __declspec(novtable) IRingtoneManagerEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnRingingStarted(ICallInfoItem *call) = 0;                        //  3  180027e90
};

//
// Offset 0x48, table 180079d58: ICallInfoItemListener (CallInfoItem.h), slot 3 is 180028450
// Offset 0x50, table 180079cf8: IPhoneNotificationSink (PhoneApi.h), slot 3 is 180028f40
//

//
// Offset 0x58, table 180079e90. Given to IProximitySensor slots 3 and 4.
//
struct __declspec(novtable) IProximitySensorEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnReadingChanged(IProximitySensor *sensor) = 0;                   //  3  180029800
};

//
// Offset 0x60, table 180079d18. Given to BootDelayNotifier 180061468.
//
struct __declspec(novtable) IBootDelayNotifierEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnBootDelayOver() = 0;                                            //  3  180022090
};
