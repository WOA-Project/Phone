/*++

Module Name:

    IncomingCallPresenter.h

Abstract:

    The window of a ringing call: who calls, and the buttons to answer it

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "Controller.h"
#include "ListPicker.h"
#include "PhoneApi.h"
#include "Text.h"

struct IVideoCallAgent;                         // slice 6

//
// What the controller fills in for Show(). 180020ce0
//
struct IncomingCallInfo
{
    Text Name;                                  // 0x000
    Text Number;                                // 0x020
    Text HiddenCallerText;                      // 0x040, "Private" and the like
    BOOL IsUnknownCaller = FALSE;               // 0x060
    Text NumberLabel;                           // 0x068, "Mobile", "Home"
    PhoneContactId Contact = {};                // 0x088
    Text OperatorText;                          // 0x098
    Text OperatorImage;                         // 0x0b8, a file
    Text ForwardedFrom;                         // 0x0d8
    BOOL IsForwarded = FALSE;                   // 0x0f8
    Text NumberLocation;                        // 0x100
    Text CallDetails;                           // 0x120
    Text CallerLocation;                        // 0x140
    Text CategoryDescription;                   // 0x160
    Text ReminderText;                          // 0x180
    BOOL CanDropAndAnswer = FALSE;              // 0x1a0
    BOOL CanAnswerWithVideo = FALSE;            // 0x1a4
    BOOL CanReplyWithText = FALSE;              // 0x1a8
    BOOL HasReminder = FALSE;                   // 0x1ac
    BOOL IsBlocked = FALSE;                     // 0x1b0
    BOOL IsVideoCall = FALSE;                   // 0x1b4
    BOOL IsRealTimeTextCall = FALSE;            // 0x1b8
    BOOL CanAnswer = TRUE;                      // 0x1bc
    BOOL IsCameraInUse = FALSE;                 // 0x1c4
};

//
// Object 180014028, table 180079100. IIncomingCallPresenterEvents is in Controller.h.
//
struct __declspec(uuid("2594ecbd-0eec-436c-9ea9-acba5cf39b88")) __declspec(novtable) IIncomingCallPresenter : IUnknown
{
    //
    // The window comes half a second later, or at once if the device is locked. isUpdate: the page hears
    // about new information even if nothing is different.
    //
    virtual HRESULT STDMETHODCALLTYPE Show(const IncomingCallInfo *info, BOOL isUpdate,
                                           IVideoCallAgent *videoCallAgent) = 0;                //  3  18000e620
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  18000ecf0
    virtual HRESULT STDMETHODCALLTYPE SetWindowActive(BOOL active) = 0;                         //  5  18000ee60

    //
    // 2: the device is not locked
    //
    virtual HRESULT STDMETHODCALLTYPE SetLockState(DWORD state) = 0;                            //  6  18000ef60
    virtual HRESULT STDMETHODCALLTYPE SetAlertMessage(PCWSTR message) = 0;                      //  7  18000f0a0
    virtual HRESULT STDMETHODCALLTYPE HideCallerImage(BOOL hide) = 0;                           //  8  18000f210

    //
    // In the East Asian versions without Korean an unknown caller has a wording of its own
    //
    virtual HRESULT STDMETHODCALLTYPE SetLanguage(LCID language, BOOL isEastAsian) = 0;         //  9  18000f300
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                               // 10  18000f430
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IIncomingCallPresenterEvents *events) = 0;      // 11  18000f490
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IIncomingCallPresenterEvents *events) = 0;   // 12  18000f5a0
};

//
// The properties of the page. The number at the end is the slot of IIncomingCallPage. Not used: 0x1a and
// 0x27.
//
enum class IncomingCallProperty : DWORD
{
    Visible = 0x00,                             //  5
    Preparing = 0x01,                           //  6
    CallerDisplayName = 0x02,                   //  7
    PhoneNumber = 0x03,                         //  8
    PhoneNumberVisible = 0x04,                  //  9
    MethodDescription = 0x05,                   // 10
    MethodDescriptionVisible = 0x06,            // 11
    NumberMethodSeparatorVisible = 0x07,        // 12
    PersonContact = 0x08,                       // 13
    CallerImageVisible = 0x09,                  // 14
    OperatorBrandingText = 0x0a,                // 15
    OperatorBrandingTextVisible = 0x0b,         // 16
    OperatorBrandingImage = 0x0c,               // 17
    OperatorBrandingImageVisible = 0x0d,        // 18
    ForwardNumber = 0x0e,                       // 19
    ForwardIndicatorVisible = 0x0f,             // 20
    AlertMessage = 0x10,                        // 21
    AlertMessageVisible = 0x11,                 // 22
    CallDetails = 0x12,                         // 23
    CallDetailsVisible = 0x13,                  // 24
    CallerLocation = 0x14,                      // 25
    CallerLocationVisible = 0x15,               // 26
    CallerCategoryDescription = 0x16,           // 27
    CallerCategoryDescriptionVisible = 0x17,    // 28
    ReminderText = 0x18,                        // 30
    ReminderPanelVisible = 0x19,                // 31
    AnswerButtonText = 0x1b,                    // 32
    SmallAnswerButtonText = 0x1c,               // 33
    AnswerButtonEnabled = 0x1d,                 // 34
    DropAndAnswerButtonVisible = 0x1e,          // 37
    AnswerWithVideoButtonVisible = 0x1f,        // 39
    AnswerWithRealTimeTextVisible = 0x20,       // 35
    TextReplyButtonVisible = 0x21,              // 40
    RemindMeButtonVisible = 0x22,               // 38
    Locked = 0x23,                              // 43
    ButtonBarEnabled = 0x24,                    // 45
    PageRequest = 0x25,                         // sent by slot 46
    CallUpdated = 0x26,                         // Show() with isUpdate
    VideoCall = 0x28,                           // 41
};

struct IIncomingCallPageEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(IncomingCallProperty property) = 0;     //  3
};

//
// What the page binds to, table 180078c50
//
struct __declspec(uuid("532f238c-4ac2-4609-9bf5-d5dfac57b52b")) __declspec(novtable) IIncomingCallPage : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetTextReplyPicker(IPickerPage **picker) = 0;             //  3  18000f6b0
    virtual HRESULT STDMETHODCALLTYPE GetRemindMePicker(IPickerPage **picker) = 0;              //  4  18000f700
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  5  18000f750
    virtual BOOL STDMETHODCALLTYPE IsPreparing() = 0;                                           //  6  18000f7b0
    virtual HRESULT STDMETHODCALLTYPE GetCallerDisplayName(HSTRING *text) = 0;                  //  7  18000f810
    virtual HRESULT STDMETHODCALLTYPE GetPhoneNumber(HSTRING *text) = 0;                        //  8  18000f950
    virtual BOOL STDMETHODCALLTYPE IsPhoneNumberVisible() = 0;                                  //  9  18000fa00
    virtual HRESULT STDMETHODCALLTYPE GetMethodDescription(HSTRING *text) = 0;                  // 10  18000fa30
    virtual BOOL STDMETHODCALLTYPE IsMethodDescriptionVisible() = 0;                            // 11  18000fac0
    virtual BOOL STDMETHODCALLTYPE IsNumberMethodSeparatorVisible() = 0;                        // 12  18000fb40
    virtual HRESULT STDMETHODCALLTYPE GetPersonContact(HSTRING *text) = 0;                      // 13  18000fbc0
    virtual BOOL STDMETHODCALLTYPE IsCallerImageVisible() = 0;                                  // 14  18000fca0
    virtual HRESULT STDMETHODCALLTYPE GetOperatorBrandingText(HSTRING *text) = 0;               // 15  18000fd10
    virtual BOOL STDMETHODCALLTYPE IsOperatorBrandingTextVisible() = 0;                         // 16  18000fda0
    virtual HRESULT STDMETHODCALLTYPE GetOperatorBrandingImage(HSTRING *text) = 0;              // 17  18000fe30
    virtual BOOL STDMETHODCALLTYPE IsOperatorBrandingImageVisible() = 0;                        // 18  18000ff10
    virtual HRESULT STDMETHODCALLTYPE GetForwardNumber(HSTRING *text) = 0;                      // 19  18000ff70
    virtual BOOL STDMETHODCALLTYPE IsForwardIndicatorVisible() = 0;                             // 20  180010120
    virtual HRESULT STDMETHODCALLTYPE GetAlertMessage(HSTRING *text) = 0;                       // 21  180010180
    virtual BOOL STDMETHODCALLTYPE IsAlertMessageVisible() = 0;                                 // 22  180010210
    virtual HRESULT STDMETHODCALLTYPE GetCallDetails(HSTRING *text) = 0;                        // 23  180010270
    virtual BOOL STDMETHODCALLTYPE IsCallDetailsVisible() = 0;                                  // 24  180010300
    virtual HRESULT STDMETHODCALLTYPE GetCallerLocation(HSTRING *text) = 0;                     // 25  180010360
    virtual BOOL STDMETHODCALLTYPE IsCallerLocationVisible() = 0;                               // 26  1800103f0
    virtual HRESULT STDMETHODCALLTYPE GetCallerCategoryDescription(HSTRING *text) = 0;          // 27  180010450
    virtual BOOL STDMETHODCALLTYPE IsCallerCategoryDescriptionVisible() = 0;                    // 28  1800104e0
    virtual BOOL STDMETHODCALLTYPE IsVideoCallCameraInUseVisible() = 0;                         // 29  180010540
    virtual HRESULT STDMETHODCALLTYPE GetReminderText(HSTRING *text) = 0;                       // 30  1800105a0
    virtual BOOL STDMETHODCALLTYPE IsReminderPanelVisible() = 0;                                // 31  180010630
    virtual HRESULT STDMETHODCALLTYPE GetAnswerButtonText(HSTRING *text) = 0;                   // 32  1800106b0
    virtual HRESULT STDMETHODCALLTYPE GetSmallAnswerButtonText(HSTRING *text) = 0;              // 33  180010760
    virtual BOOL STDMETHODCALLTYPE IsAnswerButtonEnabled() = 0;                                 // 34  1800107a0
    virtual BOOL STDMETHODCALLTYPE IsAnswerWithRealTimeTextVisible() = 0;                       // 35  1800107b0
    virtual BOOL STDMETHODCALLTYPE IsSmallAnswerButtonVisible() = 0;                            // 36  180010830
    virtual BOOL STDMETHODCALLTYPE IsDropAndAnswerButtonVisible() = 0;                          // 37  1800108f0
    virtual BOOL STDMETHODCALLTYPE IsRemindMeButtonVisible() = 0;                               // 38  180010a30
    virtual BOOL STDMETHODCALLTYPE IsAnswerWithVideoButtonVisible() = 0;                        // 39  1800109d0
    virtual BOOL STDMETHODCALLTYPE IsTextReplyButtonVisible() = 0;                              // 40  180010ad0
    virtual BOOL STDMETHODCALLTYPE IsVideoCall() = 0;                                           // 41  180010b40
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextCall() = 0;                                    // 42  180010ba0
    virtual BOOL STDMETHODCALLTYPE IsLocked() = 0;                                              // 43  180010c00

    //
    // The page has moved its cover away: the buttons work on the lock screen as well
    //
    virtual HRESULT STDMETHODCALLTYPE SetUnlocked(BOOL unlocked) = 0;                           // 44  180010c60
    virtual BOOL STDMETHODCALLTYPE IsButtonBarEnabled() = 0;                                    // 45  180010e20
    virtual HRESULT STDMETHODCALLTYPE RaisePageRequest() = 0;                                   // 46  180010eb0
    virtual HRESULT STDMETHODCALLTYPE PerformAction(IncomingCallAction action, DWORD kind) = 0; // 47  180010f10
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IIncomingCallPageEvents *events) = 0;           // 48  180011010
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IIncomingCallPageEvents *events) = 0;        // 49  180011120
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           // 50  180011230
};

//
// 18000ddd8, called by the store
//
HRESULT CreateIncomingCallPresenter(IPresenterDispatcher *dispatcher, IPickerPage *textReplyPicker,
                                    IPickerPage *remindMePicker, IIncomingCallPresenter **presenter);
