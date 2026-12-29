/*++

Module Name:

    CallProgressPresenter.h

Abstract:

    What the window of a call in progress shows and does. One object with an interface for the
    controller, one for the page and one for the page's real-time text panel.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "CallInfoItem.h"
#include "ListModel.h"
#include "ListPicker.h"

struct ICallProgressPresenterEvents;    // Controller.h
struct IPresenterDispatcher;            // DeferredCall.h
struct IProgressPart1;                  // StoreNeeds.h, the choice of the camera
struct IVideoCallAgent;                 // VideoCallAgent.h
struct IVideoRequestView;              // VideoRequestPresenter.h

//
// Object 180048d90, table 18007a840. Slots 20 to 36 of that table are internal ones of the class.
//
struct __declspec(uuid("991aa470-ee66-442d-9fac-b6eabcd329e7")) __declspec(novtable) ICallProgressPresenter : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Show(ICallInfoItem *call, DWORD callCount, IVideoCallAgent *agent) = 0; //  3  180032ce0
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                       //  4  180033110
    virtual HRESULT STDMETHODCALLTYPE HideCallerImage(BOOL hide) = 0;                   //  5  180033570
    virtual HRESULT STDMETHODCALLTYPE SetScreenOn(BOOL on) = 0;                         //  6  180033640
    virtual HRESULT STDMETHODCALLTYPE SetDeviceLock(DWORD state) = 0;                   //  7  180033770
    virtual HRESULT STDMETHODCALLTYPE SetShellReady(BOOL ready) = 0;                    //  8  1800339d0
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                     //  9  180034150

    //
    // The lines of the phone changed
    //
    virtual HRESULT STDMETHODCALLTYPE OnPhoneNotification7() = 0;                       // 10  180034190

    //
    // FALSE: the key was not used
    //
    virtual BOOL STDMETHODCALLTYPE OnBackKey() = 0;                                     // 11  180033a60
    virtual HRESULT STDMETHODCALLTYPE OnPowerKey() = 0;                                 // 12  180033be0
    virtual HRESULT STDMETHODCALLTYPE OnVolumeKey() = 0;                                // 13  180033ce0
    virtual HRESULT STDMETHODCALLTYPE SetIncomingCallVisible(BOOL visible) = 0;         // 14  180033d00
    virtual HRESULT STDMETHODCALLTYPE SetCovered(BOOL covered) = 0;                     // 15  180034030

    //
    // What the user sent last in a real-time text call
    //
    virtual HRESULT STDMETHODCALLTYPE GetLocalText(HSTRING *text) = 0;                  // 16  1800340c0
    virtual HRESULT STDMETHODCALLTYPE Advise(ICallProgressPresenterEvents *events) = 0; // 17  1800341d0
    virtual HRESULT STDMETHODCALLTYPE Unadvise(ICallProgressPresenterEvents *events) = 0; // 18  1800342e0
};

//
// What changed. The names come from the page; it does nothing with the ones that have a number.
//
enum class CallProgressProperty : DWORD
{
    ViewVisible = 0,
    CallStateDescription = 1,
    CallTransferStateDescription = 2,
    CallDuration = 3,
    CallRealTimeTextStateDescription = 4,
    CallDurationVisible = 5,
    CallIdentifier = 6,
    PhoneNumber = 7,
    PhoneNumberVisible = 8,
    MethodDescription = 9,
    MethodDescriptionVisible = 10,
    NumberMethodSeparatorVisible = 11,
    ConferenceMemberIdentifiers = 12,
    ConferenceMemberIdentifiersVisible = 13,
    ForwardNumber = 14,
    ForwardIndicatorVisible = 15,
    AccumulatorText = 16,
    AccumulatorVisible = 17,
    PasteButtonVisible = 18,
    OperatorBrandingText = 19,
    OperatorBrandingTextVisible = 20,
    ReminderText = 21,
    ReminderPanelVisible = 22,
    UseStandardCortanaImage = 23,           // never sent
    CallInformationInvokeEnabled = 24,
    AssistedDialingLinkVisible = 25,
    EndCallButtonEnabled = 26,
    KeypadToggleButtonEnabled = 27,
    KeypadVisible = 28,
    ButtonGridVisible = 29,
    SpeakerButtonVisible = 30,
    SpeakerButtonEnabled = 31,
    SpeakerButtonSelected = 32,
    MuteButtonVisible = 33,
    MuteButtonEnabled = 34,
    MuteButtonSelected = 35,
    HoldButtonVisible = 36,
    HoldButtonEnabled = 37,
    HoldButtonSelected = 38,
    ConferenceButtonVisible = 39,
    ConferenceButtonEnabled = 40,
    FlashButtonVisible = 41,
    FlashButtonEnabled = 42,
    BluetoothButtonVisible = 43,
    BluetoothButtonEnabled = 44,
    BluetoothButtonSelected = 45,
    AddCallButtonVisible = 46,
    AddCallButtonEnabled = 47,
    PrivateButtonVisible = 48,
    PrivateButtonEnabled = 49,
    DropFromConferenceButtonVisible = 50,
    DropFromConferenceButtonEnabled = 51,
    SendButtonVisible = 52,
    SendButtonEnabled = 53,
    RosterButtonVisible = 54,
    RosterButtonEnabled = 55,
    Everything = 56,                        // the window shows another call than before
    CallEnded = 57,
    ContactImageVisible = 58,
    VideoButtonVisible = 59,
    VideoButtonText = 60,
    VideoButtonEnabled = 61,
    RealTimeTextButtonVisible = 62,
    RealTimeTextButtonEnabled = 63,
    RealTimeTextButtonSelected = 64,
    WaitCursorVisible = 65,
    DimActiveCall = 66,
    Property67 = 67,                        // a new call
    VideoCall = 68,
    VideoButtonsVisible = 69,               // 69, 70 and 80: the buttons over the picture
    VideoButtonsPinned = 70,
    Property72 = 72,
    CallState = 73,
    Property74 = 74,
    Property76 = 76,
    Property78 = 78,
    Property79 = 79,
    Property80 = 80,
    VideoLayout = 81,                       // orientation, visibility of the picture
    RecordButtonVisible = 82,
    RecordButtonEnabled = 83,
    RecordButtonSelected = 84,
    ExplicitCallTransferButtonVisible = 85,
    ExplicitCallTransferButtonEnabled = 86,
    WiFiCallDisconnectErrorText = 87,
    WiFiCallDisconnectErrorTextVisible = 88,
    RealTimeTextCall = 89,
    RealTimeTextChatButtonEnabled = 90,
    RealTimeTextChatButtonVisible = 91,
    RealTimeTextProperty92 = 92,            // 92 to 98: the text panel
    RealTimeTextProperty93 = 93,
    RealTimeTextProperty94 = 94,
    RealTimeTextProperty95 = 95,
    RealTimeTextProperty96 = 96,
    RealTimeTextProperty97 = 97,
    ReceivedText = 98,
    InputPaneDisplayArea = 99,              // never sent
    RealTimeTextChatCardVisible = 100,
    RealTimeTextProperty101 = 101,
    RealTimeTextProperty102 = 102,
    EverythingOfNewCall = 103,
};

struct ICallProgressViewEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(CallProgressProperty property) = 0; //  3
};

struct IRealTimeTextViewEvents : IUnknown
{
    //
    // Another listener than this one sent a text
    //
    virtual HRESULT STDMETHODCALLTYPE OnTextSent() = 0;                                 //  3
};

//
// The real-time text panel. Offset 0x30, table 18007a6e0. The methods with the names of
// ICallProgressView are the same ones. How the page uses 10, 11 and 17 to 20 was not looked up,
// their names are guesses.
//
struct __declspec(uuid("bd90e145-d367-4b4f-a602-0fd9d11bce3d")) __declspec(novtable) IRealTimeTextView : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IRealTimeTextViewEvents *events) = 0;   //  3  18003bda0
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IRealTimeTextViewEvents *events) = 0; //  4  18003beb0
    virtual HRESULT STDMETHODCALLTYPE GetContactId(HSTRING *id) = 0;                    //  5  180049300
    virtual BOOL STDMETHODCALLTYPE IsContactImageVisible() = 0;                         //  6  180049270
    virtual HRESULT STDMETHODCALLTYPE GetCallDuration(HSTRING *duration) = 0;           //  7  1800491a0
    virtual BOOL STDMETHODCALLTYPE IsCallDurationVisible() = 0;                         //  8  1800491d0
    virtual BOOL STDMETHODCALLTYPE IsCallDimmed() = 0;                                  //  9  180049100
    virtual BOOL STDMETHODCALLTYPE IsTextPanelEnabled() = 0;                            // 10  1800383e0
    virtual BOOL STDMETHODCALLTYPE IsTextPanelVisible() = 0;                            // 11  180038460
    virtual BOOL STDMETHODCALLTYPE IsEndCallButtonEnabled() = 0;                        // 12  180049190
    virtual HRESULT STDMETHODCALLTYPE ToggleSpeaker() = 0;                              // 13  180049280
    virtual HRESULT STDMETHODCALLTYPE ToggleMute() = 0;                                 // 14  180049330
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextCall() = 0;                            // 15  180049110
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextChatCardVisible() = 0;                 // 16  180049260
    virtual BOOL STDMETHODCALLTYPE IsTextInputVisible() = 0;                            // 17  180038460
    virtual BOOL STDMETHODCALLTYPE IsTextInputEnabled() = 0;                            // 18  1800384a0
    virtual BOOL STDMETHODCALLTYPE IsTextSendVisible() = 0;                             // 19  180038460
    virtual BOOL STDMETHODCALLTYPE IsTextSendEnabled() = 0;                             // 20  1800384a0

    //
    // The last piece that came, the last piece that went, all of the other side, all of this side
    //
    virtual HRESULT STDMETHODCALLTYPE GetReceivedText(HSTRING *text) = 0;               // 21  180038620
    virtual HRESULT STDMETHODCALLTYPE GetLocalText(HSTRING *text) = 0;                  // 22  180049240
    virtual HRESULT STDMETHODCALLTYPE GetAllRemoteText(HSTRING *text) = 0;              // 23  180038720
    virtual HRESULT STDMETHODCALLTYPE GetAllLocalText(HSTRING *text) = 0;               // 24  180038520
    virtual HRESULT STDMETHODCALLTYPE GetPasteLabel(HSTRING *text) = 0;                 // 25  180038820
    virtual HRESULT STDMETHODCALLTYPE GetCopyLabel(HSTRING *text) = 0;                  // 26  1800388b0
    virtual HRESULT STDMETHODCALLTYPE GetSelectAllLabel(HSTRING *text) = 0;             // 27  180038940
    virtual HRESULT STDMETHODCALLTYPE SetRealTimeTextChatCardVisible(BOOL visible) = 0; // 28  180049180

    //
    // sender does not get OnTextSent()
    //
    virtual HRESULT STDMETHODCALLTYPE SendText(PCWSTR text, IRealTimeTextViewEvents *sender) = 0; // 29  18003b7a0
    virtual HRESULT STDMETHODCALLTYPE EndCall() = 0;                                    // 30  180049220
};

//
// What the page binds to. Offset 8, table 18007aa00.
//
struct __declspec(uuid("3c8a147a-cb76-42b4-899b-3c57412d59ff")) __declspec(novtable) ICallProgressView : IUnknown
{
    //
    // Without a new reference
    //
    virtual HRESULT STDMETHODCALLTYPE GetRealTimeTextView(IRealTimeTextView **view) = 0; //  3  1800343f0
    virtual HRESULT STDMETHODCALLTYPE GetRealTimeTextStateDescription(HSTRING *text) = 0; //  4  1800345a0
    virtual HRESULT STDMETHODCALLTYPE GetListPickerPage(IPickerPage **page) = 0;        //  5  180034410
    virtual HRESULT STDMETHODCALLTYPE GetListModelPage(IListModelPage **page) = 0;      //  6  180034480
    virtual HRESULT STDMETHODCALLTYPE GetVideoQuestionView(IVideoRequestView **view) = 0; //  7  1800344f0
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                     //  8  180034540

    virtual HRESULT STDMETHODCALLTYPE GetCallStateDescription(HSTRING *text) = 0;       //  9  1800345d0
    virtual HRESULT STDMETHODCALLTYPE GetCallTransferStateDescription(HSTRING *text) = 0; // 10  180034980
    virtual HRESULT STDMETHODCALLTYPE GetCallDuration(HSTRING *duration) = 0;           // 11  180034a70
    virtual BOOL STDMETHODCALLTYPE IsCallDurationVisible() = 0;                         // 12  180034d10
    virtual HRESULT STDMETHODCALLTYPE GetCallIdentifier(HSTRING *text) = 0;             // 13  180034de0
    virtual HRESULT STDMETHODCALLTYPE GetPhoneNumber(HSTRING *text) = 0;                // 14  180034ee0
    virtual BOOL STDMETHODCALLTYPE IsPhoneNumberVisible() = 0;                          // 15  180034f90
    virtual HRESULT STDMETHODCALLTYPE GetMethodDescription(HSTRING *text) = 0;          // 16  180034fc0
    virtual BOOL STDMETHODCALLTYPE IsMethodDescriptionVisible() = 0;                    // 17  1800350c0
    virtual BOOL STDMETHODCALLTYPE IsNumberMethodSeparatorVisible() = 0;                // 18  1800351b0
    virtual HRESULT STDMETHODCALLTYPE GetConferenceMemberIdentifiers(HSTRING *text) = 0; // 19  180035230
    virtual BOOL STDMETHODCALLTYPE AreConferenceMemberIdentifiersVisible() = 0;         // 20  180035550
    virtual HRESULT STDMETHODCALLTYPE GetForwardNumber(HSTRING *text) = 0;              // 21  1800355d0
    virtual BOOL STDMETHODCALLTYPE IsForwardIndicatorVisible() = 0;                     // 22  180035840
    virtual HRESULT STDMETHODCALLTYPE GetAccumulatorText(HSTRING *text) = 0;            // 23  1800358c0
    virtual BOOL STDMETHODCALLTYPE IsAccumulatorVisible() = 0;                          // 24  180035950
    virtual BOOL STDMETHODCALLTYPE IsPasteButtonVisible() = 0;                          // 25  180035990
    virtual HRESULT STDMETHODCALLTYPE GetOperatorBrandingText(HSTRING *text) = 0;       // 26  180035a30
    virtual BOOL STDMETHODCALLTYPE IsOperatorBrandingTextVisible() = 0;                 // 27  180035dc0
    virtual HRESULT STDMETHODCALLTYPE GetReminderText(HSTRING *text) = 0;               // 28  180035e30
    virtual BOOL STDMETHODCALLTYPE IsReminderPanelVisible() = 0;                        // 29  180035f30
    virtual BOOL STDMETHODCALLTYPE IsCallInformationInvokeEnabled() = 0;                // 30  180036040
    virtual BOOL STDMETHODCALLTYPE IsAssistedDialingLinkVisible() = 0;                  // 31  1800361a0
    virtual BOOL STDMETHODCALLTYPE IsEndCallButtonEnabled() = 0;                        // 32  180036220
    virtual HRESULT STDMETHODCALLTYPE GetContactId(HSTRING *id) = 0;                    // 33  180033870
    virtual BOOL STDMETHODCALLTYPE IsContactImageVisible() = 0;                         // 34  1800337d0
    virtual BOOL STDMETHODCALLTYPE IsKeypadToggleButtonEnabled() = 0;                   // 35  1800362a0
    virtual BOOL STDMETHODCALLTYPE IsKeypadVisible() = 0;                               // 36  1800363e0
    virtual BOOL STDMETHODCALLTYPE IsButtonGridVisible() = 0;                           // 37  180036460

    //
    // The buttons
    //
    virtual BOOL STDMETHODCALLTYPE IsSpeakerButtonVisible() = 0;                        // 38  180007e60
    virtual BOOL STDMETHODCALLTYPE IsSpeakerButtonEnabled() = 0;                        // 39  1800364e0
    virtual BOOL STDMETHODCALLTYPE IsSpeakerButtonSelected() = 0;                       // 40  1800365c0
    virtual BOOL STDMETHODCALLTYPE IsMuteButtonVisible() = 0;                           // 41  180007e60
    virtual BOOL STDMETHODCALLTYPE IsMuteButtonEnabled() = 0;                           // 42  180036660
    virtual BOOL STDMETHODCALLTYPE IsMuteButtonSelected() = 0;                          // 43  180036720
    virtual BOOL STDMETHODCALLTYPE IsHoldButtonVisible() = 0;                           // 44  180036780
    virtual BOOL STDMETHODCALLTYPE IsHoldButtonEnabled() = 0;                           // 45  1800367f0
    virtual BOOL STDMETHODCALLTYPE IsHoldButtonSelected() = 0;                          // 46  1800368f0
    virtual BOOL STDMETHODCALLTYPE IsConferenceButtonVisible() = 0;                     // 47  180036950
    virtual BOOL STDMETHODCALLTYPE IsConferenceButtonEnabled() = 0;                     // 48  180007e60
    virtual BOOL STDMETHODCALLTYPE IsFlashButtonVisible() = 0;                          // 49  1800369c0
    virtual BOOL STDMETHODCALLTYPE IsFlashButtonEnabled() = 0;                          // 50  180036a30
    virtual HRESULT STDMETHODCALLTYPE GetVideoButtonText(HSTRING *text) = 0;            // 51  180036c70
    virtual BOOL STDMETHODCALLTYPE IsVideoButtonVisible() = 0;                          // 52  180036cc0
    virtual BOOL STDMETHODCALLTYPE IsVideoButtonEnabled() = 0;                          // 53  180037000
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextButtonVisible() = 0;                   // 54  180036db0
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextButtonEnabled() = 0;                   // 55  180036f20
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextButtonSelected() = 0;                  // 56  180036d30
    virtual BOOL STDMETHODCALLTYPE IsBluetoothButtonVisible() = 0;                      // 57  180007e60
    virtual BOOL STDMETHODCALLTYPE IsBluetoothButtonEnabled() = 0;                      // 58  1800370f0
    virtual BOOL STDMETHODCALLTYPE IsBluetoothButtonSelected() = 0;                     // 59  1800371b0
    virtual BOOL STDMETHODCALLTYPE IsAddCallButtonVisible() = 0;                        // 60  180037210
    virtual BOOL STDMETHODCALLTYPE IsAddCallButtonEnabled() = 0;                        // 61  180037260
    virtual BOOL STDMETHODCALLTYPE IsPrivateButtonVisible() = 0;                        // 62  180037320
    virtual BOOL STDMETHODCALLTYPE IsPrivateButtonEnabled() = 0;                        // 63  180037390
    virtual BOOL STDMETHODCALLTYPE IsDropFromConferenceButtonVisible() = 0;             // 64  180037410
    virtual BOOL STDMETHODCALLTYPE IsDropFromConferenceButtonEnabled() = 0;             // 65  180037490
    virtual BOOL STDMETHODCALLTYPE IsSendButtonVisible() = 0;                           // 66  180037510
    virtual BOOL STDMETHODCALLTYPE IsSendButtonEnabled() = 0;                           // 67  180007e60

    //
    // Video calls. The names of 68 to 76, 78, 81 and 82 are guesses.
    //
    virtual BOOL STDMETHODCALLTYPE IsSwitchCameraButtonVisible() = 0;                   // 68  180037580
    virtual BOOL STDMETHODCALLTYPE IsSwitchCameraButtonEnabled() = 0;                   // 69  180037600
    virtual BOOL STDMETHODCALLTYPE IsDropVideoButtonVisible() = 0;                      // 70  180037210
    virtual BOOL STDMETHODCALLTYPE IsDropVideoButtonEnabled() = 0;                      // 71  180037690
    virtual BOOL STDMETHODCALLTYPE IsVideoPanelVisible() = 0;                           // 72  180037580
    virtual BOOL STDMETHODCALLTYPE CanPinVideoButtons() = 0;                            // 73  180037740
    virtual BOOL STDMETHODCALLTYPE IsAddVideoButtonVisible() = 0;                       // 74  1800377e0
    virtual BOOL STDMETHODCALLTYPE IsAddVideoButtonEnabled() = 0;                       // 75  180037850
    virtual BOOL STDMETHODCALLTYPE AreCallDetailsVisible() = 0;                         // 76  1800378d0
    virtual BOOL STDMETHODCALLTYPE IsWaitCursorVisible() = 0;                           // 77  180037990
    virtual BOOL STDMETHODCALLTYPE IsCallDimmed() = 0;                                  // 78  180037a10
    virtual BOOL STDMETHODCALLTYPE IsOutgoingCall() = 0;                                // 79  180037ad0
    virtual BOOL STDMETHODCALLTYPE IsVideoCall() = 0;                                   // 80  180037b50
    virtual BOOL STDMETHODCALLTYPE AreVideoButtonsVisible() = 0;                        // 81  180037bd0
    virtual BOOL STDMETHODCALLTYPE AreVideoButtonsPinned() = 0;                         // 82  180037c90

    //
    // 1, 2 or 8 like DisplayOrientations. 1 without a picture.
    //
    virtual DWORD STDMETHODCALLTYPE GetOrientation() = 0;                               // 83  180037d70

    virtual BOOL STDMETHODCALLTYPE IsRecordButtonVisible() = 0;                         // 84  180037e40
    virtual BOOL STDMETHODCALLTYPE IsRecordButtonEnabled() = 0;                         // 85  180037e90
    virtual BOOL STDMETHODCALLTYPE IsRecordButtonSelected() = 0;                        // 86  180037f50
    virtual BOOL STDMETHODCALLTYPE IsExplicitCallTransferButtonVisible() = 0;           // 87  180037fd0
    virtual BOOL STDMETHODCALLTYPE IsExplicitCallTransferButtonEnabled() = 0;           // 88  180038060
    virtual HRESULT STDMETHODCALLTYPE GetWiFiCallDisconnectErrorText(HSTRING *text) = 0; // 89  1800380e0
    virtual BOOL STDMETHODCALLTYPE IsWiFiCallDisconnectErrorTextVisible() = 0;          // 90  1800381e0
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextCall() = 0;                            // 91  1800382b0
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextChatButtonEnabled() = 0;               // 92  180038330
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextChatButtonVisible() = 0;               // 93  1800383c0
    virtual BOOL STDMETHODCALLTYPE IsRealTimeTextChatCardVisible() = 0;                 // 94  1800389d0
    virtual BOOL STDMETHODCALLTYPE IsRosterButtonVisible() = 0;                         // 95  180038a80
    virtual BOOL STDMETHODCALLTYPE IsRosterButtonEnabled() = 0;                         // 96  180038a80

    //
    // Whether there is something to paste
    //
    virtual HRESULT STDMETHODCALLTYPE SetCanPaste(BOOL canPaste) = 0;                   // 97  180038ac0

    //
    // What the user does
    //
    virtual HRESULT STDMETHODCALLTYPE EndCall() = 0;                                    // 98  180038b90
    virtual HRESULT STDMETHODCALLTYPE ToggleSpeaker() = 0;                              // 99  180038ca0
    virtual HRESULT STDMETHODCALLTYPE ToggleMute() = 0;                                 // 100  180038db0
    virtual HRESULT STDMETHODCALLTYPE ToggleHold() = 0;                                 // 101  180038e80
    virtual HRESULT STDMETHODCALLTYPE StartConference() = 0;                            // 102  180038f70
    virtual HRESULT STDMETHODCALLTYPE Flash() = 0;                                      // 103  180039020
    virtual HRESULT STDMETHODCALLTYPE ToggleBluetooth() = 0;                            // 104  1800390d0
    virtual HRESULT STDMETHODCALLTYPE AddCall() = 0;                                    // 105  180039190
    virtual HRESULT STDMETHODCALLTYPE ChoosePrivate() = 0;                              // 106  1800392e0
    virtual HRESULT STDMETHODCALLTYPE ChooseDropFromConference() = 0;                   // 107  1800394f0
    virtual HRESULT STDMETHODCALLTYPE SendWaitingTones() = 0;                           // 108  180039700
    virtual HRESULT STDMETHODCALLTYPE UpgradeToVideo() = 0;                             // 109  180039960
    virtual HRESULT STDMETHODCALLTYPE ToggleRealTimeText() = 0;                         // 110  180039860
    virtual HRESULT STDMETHODCALLTYPE AddVideo() = 0;                                   // 111  180039c30
    virtual HRESULT STDMETHODCALLTYPE DropVideo() = 0;                                  // 112  180039ce0
    virtual HRESULT STDMETHODCALLTYPE ToggleVideoButtonsPinned() = 0;                   // 113  180039d90
    virtual HRESULT STDMETHODCALLTYPE ChooseCamera() = 0;                               // 114  180039e30
    virtual HRESULT STDMETHODCALLTYPE ToggleVideoButtons() = 0;                         // 115  180039f70

    //
    // done: the roster is on the screen
    //
    virtual HRESULT STDMETHODCALLTYPE ShowCallInformation(BOOL *done) = 0;              // 116  18003a910
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                       // 117  18003ac70
    virtual HRESULT STDMETHODCALLTYPE OpenPhoneSettings() = 0;                          // 118  18003acb0
    virtual HRESULT STDMETHODCALLTYPE ToggleKeypad() = 0;                               // 119  18003ad60
    virtual HRESULT STDMETHODCALLTYPE SendTone(WCHAR tone) = 0;                         // 120  18003ae00
    virtual HRESULT STDMETHODCALLTYPE OnKeypadKey(WCHAR tone, BOOL isDown) = 0;         // 121  18003aff0
    virtual HRESULT STDMETHODCALLTYPE PasteTones(PCWSTR tones) = 0;                     // 122  18003b2a0
    virtual HRESULT STDMETHODCALLTYPE OpenAssistedDialingLink() = 0;                    // 123  18003b3d0
    virtual HRESULT STDMETHODCALLTYPE ToggleRecording() = 0;                            // 124  18003b510
    virtual HRESULT STDMETHODCALLTYPE TransferCall() = 0;                               // 125  18003b6f0
    virtual HRESULT STDMETHODCALLTYPE SetRealTimeTextChatCardVisible(BOOL visible) = 0; // 126  18003b8d0
    virtual HRESULT STDMETHODCALLTYPE ShowRoster() = 0;                                 // 127  18003b960

    virtual HRESULT STDMETHODCALLTYPE AddEvents(ICallProgressViewEvents *events) = 0;   // 128  18003bb80
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(ICallProgressViewEvents *events) = 0; // 129  18003bc90
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                   // 130  18003bfc0
};

//
// The other interfaces of the object: ICallInfoItemListener at 0x10 (table 18007a528, slot 3
// 18003cef0), IListPickerEvents at 0x18 (18007a588, 18003f7f0 and 18003fce0) and again for the list
// model at 0x38 (18007a408, 18003ff90 and 180040110), ICameraPickerEvents at 0x20 (18007a568,
// 18003fd60), IVideoRequestViewEvents at 0x28 (18007a548, 180040190), IVideoCallAgentListener at 0x40
// (18007a968, 18003f4c0), IOneShotTimerEvents at 0x48 (18007a7d8, 1800403b0)
//

//
// 180031a70, called by the store
//
HRESULT CreateCallProgressPresenter(IListPicker *picker, IProgressPart1 *cameraPicker, IPresenterDispatcher *dispatcher,
                                    IListModel *listModel, ICallProgressPresenter **presenter);

//
// The second interface of the same object, with a new reference
//
HRESULT GetCallProgressView(ICallProgressPresenter *presenter, ICallProgressView **view);
HRESULT ShutdownCallProgressPresenter(ICallProgressPresenter *presenter);
