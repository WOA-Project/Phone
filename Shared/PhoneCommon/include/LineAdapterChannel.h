/*++

Module Name:

    LineAdapterChannel.h

Abstract:

    The calls that later phone services no longer offer, over a local pipe into the phone
    service. Shared by the adapter (server) and the PhoneOm.dll of the call settings app
    (client).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>

#define CHANNEL_PIPE L"\\\\.\\pipe\\CellularLineAdapter"
const DWORD channelVersion =
    3; // 2: longer text, and the commands from 15 on; 3: video capabilities can take a while, and
       // the commands after ChannelGetChange
const DWORD channelText = 768;

//
// One of the two is set after every change: the one with the lowest bit of the change number. A
// client that has seen change n waits for the other one, for at most channelPoll milliseconds, and
// then sends ChannelGetChange.
//
#define CHANNEL_EVENT L"Global\\CellularLineAdapterChange%lu"
const DWORD channelPoll = 5000;

enum ChannelCommand : DWORD
{
    ChannelSetCallForwarding =
        1, // A on, B 0 every kind of call, 1 or 2 as in the old API; Text number. Async
    ChannelRefreshCallForwarding, // the answer arrives in the line state
    ChannelQueryCallerIdSupport,
    ChannelSetVoicemailNumber,  // A use Text instead of the number of the network. Async
    ChannelGetVoicemailNumbers, // Text line name; returns Text default, Text2 own number, A own
                                // number used
    ChannelGetLineState,        // see ChannelReply
    ChannelSendServiceText,     // Text answer in a service code (USSD) session
    ChannelCancelServiceText,
    ChannelExitEmergencyMode, // Async
    ChannelConference,        // A, B calls or conferences. Works without a line. Async
    ChannelPrivate,           // A call. Works without a line. Async
    ChannelSetCallEndpoint,   // A earpiece 0, speaker 1, Bluetooth 5, automatic 7. No line
    ChannelGetCallEndpoint,   // returns A. No line
    ChannelGetOperation, // A number from an async command; Result is E_PENDING until it is done;
                         // returns A value. No line

    //
    // Visual voicemail
    //
    ChannelActivateVoicemail,    // A on
    ChannelSyncVoicemail,        // A reason
    ChannelSetVoicemailPassword, // Text
    ChannelGetVoicemailSetup,    // returns A complete, B supports local setup
    ChannelSetVoicemailSetup,    // A complete
    ChannelGetVoicemailBranding, // returns Text
    ChannelGetVoicemailAccessor, // returns Text path, Text2 class id
    ChannelMarkDataAffinitySeen,
    ChannelClearVoicemailCount,

    //
    // Video calls
    //
    ChannelRefreshVideoSetting,
    ChannelSetVideoSetting,      // A on. Async
    ChannelGetVideoState,        // returns A the setting can be changed
    ChannelGetVideoSharing,      // returns A, B
    ChannelSetVideoSharing,      // A on
    ChannelVideoCall,            // A call, B ChannelVideo, C paused. Async
    ChannelGetVideoCapabilities, // Text number, country code, one per line; returns A, or B an
                                 // operation whose value is the answer. No line

    //
    // Calls. The line belongs to the call, so none is needed.
    //
    ChannelRealTimeText, // A call, B ChannelText, Text. Async
    ChannelTransfer,     // with a line. Async
    ChannelGetCall, // A call; returns A conference, B state, C direction, D recording state, Text
                    // number
    ChannelGetConference, // A conference (0: the calls outside of one), B index; returns A call, B
                          // number of calls; S_FALSE: no such index. No line
    ChannelLookupCaller,  // A call
    ChannelRecord,        // A call or conference, B ChannelRecording. Async
    ChannelGetRecordingApplication, // A index; returns Text family name, Text2 name, A supported, B
                                    // chosen, C count. No line
    ChannelGetPreferredRecorder,    // returns Text. No line
    ChannelSetPreferredRecorder,    // A 0 none, else Text. No line

    //
    // The rest
    //
    ChannelGetNetworkAlert,      // returns Text. No line
    ChannelRefreshEmergencyMode, // No line
    ChannelGetSetting,           // A ChannelSetting; returns A. No line
    ChannelGetUpgradeLine,       // returns Text. No line
    ChannelSetUpgradeLine,       // the line, which is one of an app
    ChannelMapNumber,   // A ChannelMap, B international, Text number, operator, country, one per
                        // line; returns Text. No line
    ChannelGetBranding, // Text: six numbers, then three texts, one per line; returns Text. No line.
                        // See PhoneOm.cpp
    ChannelGetServiceResult, // returns Text, A number of the result, B its HRESULT, C 1 an answer
                             // is expected. No line
    ChannelSetLineCapabilities, // A capabilities, B 1 add, 0 remove. Administrators only
    ChannelGetChange, // A last change seen, or ~0; returns A change, B newest, C event (19564
                      // numbers), D value, Text line. S_FALSE: none. No line

    //
    // What the reduced service lost of a call, and of the things around it
    //
    ChannelGetCallDetails,    // A call; returns ChannelCallDetails in Text2, and what the caller ID
                              // app said in Text and A, as for ChannelSetCallOrigin
    ChannelUpgradeCall,       // A call, B ChannelUpgrade, C capabilities of the app line; returns A
                              // ChannelUpgradeState, Text id of the upgrade or empty
    ChannelSetForegroundLine, // the line, or none. No line has to exist
    ChannelGetForegroundLine, // returns A 1 as set, 2 the line with a call, 0 not known; Text line.
                              // No line
    ChannelStoreNotification, // Text id, arguments, then key and value of every input, separated by
                              // channelSeparator; returns Text the address to open.
                              // No line
    ChannelTakeNotification,  // Text id, A 1 the answer is not needed any more; returns Text
                              // arguments, Text2 keys and values, A their number. No line
    ChannelShowNoVoicemail,   // says that no voicemail number is set

    //
    // An adapter without them answers E_NOTIMPL, so the version stays the same.
    //
    ChannelGetComponentInfo, // with a line; returns its CellularApiComponentInfo in Text2
    ChannelGetVoiceRoaming,  // with a line; returns A calls are blocked while roaming
    ChannelNextDialog,       // the next message of the service that no program asked for yet;
                             // returns Text id, Text2 title, text and buttons, separated by
                             // channelSeparator, A 1 the last part is the text of a checkbox.
                             // S_FALSE: none. No line
    ChannelDialogState,      // Text id; S_FALSE: the message is not needed any more. No line
    ChannelAskUpgrade,       // asks whether the held call may end for a video call; returns Text
                             // id for ChannelTakeNotification, Text2 the button that says yes,
                             // which is then in its arguments. No line
    ChannelShowCallError,    // with a line; A the number of an error that the phone service told
                             // its listeners. It no longer says it to the user itself

    //
    // The caller ID app. App containers with the capability phoneCall can use the first two
    //
    ChannelSetCallOrigin, // Line the id of the request that the event had, A CallOriginPart, Text
                          // category, description, location, name, picture, separated by
                          // channelSeparator
    ChannelCallerIdApp,   // A ChannelCallerId; returns A 1 if the program is the caller ID app.
                          // Asking returns Text id of the question; S_FALSE: it is already
    ChannelTextReplied,   // Text the number of a caller who gets a text instead of an answer
    ChannelAsk            // A ChannelQuestion. For MobileNetworkingService, administrators only. No line
};

enum ChannelQuestion : DWORD
{
    ChannelQuestionShow,    // Text title, text and buttons, separated by channelSeparator; B 1 the
                            // first button also opens the cellular settings; returns Text id
    ChannelQuestionAnswer,  // Text id; returns Text the button. E_PENDING: not answered yet,
                            // E_FAIL: not known
    ChannelQuestionWithdraw // Text id
};

enum ChannelCallerId : DWORD
{
    ChannelCallerIdIsChosen,
    ChannelCallerIdAsk,        // Text name of the app
    ChannelCallerIdDialogState // Text id of the question; S_OK: not answered yet
};

enum CallOriginPart : DWORD // as in PhoneCallOriginInfo
{
    OriginCategory = 1,
    OriginDescription = 2,
    OriginLocation = 4,
    OriginName = 8,
    OriginPicture = 16
};

const DWORD channelComponentInfo = 140; // bytes of CellularApiComponentInfo: valid parts, modem,
                                        // slot, SIM and its voice line, IMSI

enum ChannelVideo : DWORD
{
    ChannelVideoLocalOff,
    ChannelVideoLocalOn,
    ChannelVideoAdd,
    ChannelVideoDrop,
    ChannelVideoAccept,
    ChannelVideoReject,
    ChannelVideoPause
};

enum ChannelText : DWORD
{
    ChannelTextSend,
    ChannelTextAccept,
    ChannelTextUpgrade,
    ChannelTextDowngrade
};

enum ChannelRecording : DWORD
{
    ChannelRecordingStart,
    ChannelRecordingPause,
    ChannelRecordingFinish
};

enum ChannelMap : DWORD
{
    ChannelMapAssisted,
    ChannelMapIddToPlus,
    ChannelMapPlusToPrefix
};

const WCHAR channelSeparator = 0x1F;

enum ChannelUpgrade : DWORD
{
    ChannelUpgradeStart,
    ChannelUpgradeConfirm,
    ChannelUpgradeCancel,
    ChannelUpgradeDone,
    ChannelUpgradeFailed,
    ChannelUpgradeStartAnyway
}; // start: S_FALSE while another call is held; anyway: ends that one

//
// CallUpgradeState of the old service
//
enum ChannelUpgradeState : DWORD
{
    UpgradeNotPossible = 1,
    UpgradeNotActive = 6,
    UpgradePossible = 7,
    UpgradeConfirming = 9,
    UpgradeRunning = 12,
    UpgradeEnded = 11
};

//
// The fields of the old call information that the reduced service has no place for. The numbers are
// their offsets there.
//
struct ChannelCallDetails
{
    DWORD Conference; // 3048
    DWORD Value3076;
    DWORD Flags;     // 3056: 0x80 as the provider says, 0x200 the call was forwarded
    DWORD Upgrade;   // 3248 ChannelUpgradeState
    DWORD Values[7]; // 3784
    DWORD Value5248;
    DWORD RemoteHold;  // 5764
    DWORD Participant; // 5776 of a conference that the network holds
    DWORD Value6576, Value6584;
    WCHAR Forwarded[64]; // 864
    WCHAR Text6298[129];
    DWORD Verbs; // what the provider can do with the call now, bits of CallVerbs of the old service
};

enum ChannelSetting : DWORD
{
    ChannelAssistedDial,
    ChannelContinuousDtmf,
    ChannelRealTimeTextFeature,
    ChannelVideoFeature,
    ChannelVideoCalling
};

struct ChannelRequest
{
    DWORD Version;
    DWORD Command;
    GUID Line;
    DWORD A, B, C, D;
    WCHAR Text[channelText];
};

struct ChannelReply
{
    HRESULT Result;
    DWORD A, B, C, D; // async: A operation. Line state: A forwarding on, B voicemail count, C
                      // urgent or -1, D see below
    WCHAR Text[channelText];  // line state: forwarding number
    WCHAR Text2[channelText]; // line state: voicemail number
};

//
// D of the line state: bit 0 voicemail count known, bit 1 emergency callback mode, bits 8 to 15
// visual voicemail provisioning, bits 16 to 23 its connectivity.
//

/*++

Routine Description:

    The server takes one client at a time, so another one can be first between waiting and
    opening.

--*/

inline HANDLE
OpenChannel()
{
    for (int attempt = 0;; attempt++)
    {
        if (!WaitNamedPipeW(CHANNEL_PIPE, 5000))
        {
            return INVALID_HANDLE_VALUE;
        }
        //
        // The server learns who calls, but can not act as the caller.
        //
        HANDLE pipe = CreateFileW(
            CHANNEL_PIPE, FILE_READ_DATA | FILE_WRITE_DATA | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE, 0,
            nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE || GetLastError() != ERROR_PIPE_BUSY || attempt == 20)
        {
            return pipe;
        }
    }
}

inline HRESULT
CallChannel(ChannelRequest &request,
            ChannelReply &reply)
{
    DWORD size = 0;
    request.Version = channelVersion;
    ZeroMemory(&reply, sizeof(reply));
    HANDLE pipe = OpenChannel();
    if (pipe == INVALID_HANDLE_VALUE)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    DWORD mode = PIPE_READMODE_MESSAGE;
    HRESULT hr = SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) &&
                         TransactNamedPipe(pipe, &request, sizeof(request), &reply, sizeof(reply),
                                           &size, nullptr)
                     ? S_OK
                     : HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(pipe);
    if (SUCCEEDED(hr) && size != sizeof(reply))
    {
        hr = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }
    return FAILED(hr) ? hr : reply.Result;
}
