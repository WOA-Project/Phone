/*++

Module Name:

    PhoneApi.h

Abstract:

    What the presenters use of PhoneOm.dll and PhoneUtil.dll, with the structures of build 19041.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <objbase.h>
#include <stddef.h>

typedef DWORD PhoneCallId;

enum PhoneCallState : DWORD
{
    CallStateNone = 0,          // shown like an active call
    CallStateIncoming = 1,
    CallStateDialing = 2,
    CallStateActive = 3,
    CallStateHeld = 4,
    CallStateEnded = 5,
};

//
// Why a call ended, as far as the presenters look at it
//
enum PhoneCallEndReason : DWORD
{
    EndReasonDropped = 1,
    EndReasonBusy = 9,
    EndReasonCongestion = 10,
    EndReasonBusyRemote = 23,   // the same text as 9
    EndReason25 = 25,           // the controller does not show the call then
};

enum PhoneCallerIdState : DWORD
{
    CallerIdState0 = 0,         // these two have a text of PhoneUtil instead of the number
    CallerIdState1 = 1,
    CallerIdAvailable = 2,
    CallerIdState3 = 3,         // "In call" instead of the number
};

enum PhoneCallKind : DWORD
{
    CallKindVoice = 0,
    CallKindVideo = 1,
    CallKindRealTimeText = 2,
};

enum PhoneCallTransferState : DWORD
{
    TransferStateNone = 0,
    TransferStateTransferring = 1,
    TransferStateSuccessful = 2,
    TransferStateFailed = 3,
};

enum PhoneUpgradeState : DWORD  // moving the call to the line that can do video
{
    UpgradeStatePreparing = 8,
    UpgradeStateConfirm = 9,    // the held call would end, the user has to agree
};

//
// Bits of PhoneCallInfo::Flags
//
const DWORD CallFlagBit2 = 0x4;
const DWORD CallFlagBit5 = 0x20;
const DWORD CallFlagBit7 = 0x80;        // as the provider says
const DWORD CallFlagForwarded = 0x200;
const DWORD CallFlagBit14 = 0x4000;

struct PhoneContactId
{
    DWORD Values[3];
};

//
// PH_CALL_INFO. Names with a number are fields whose meaning is not known.
//
struct PhoneCallInfo
{
    WCHAR Name[80];             // 0
    WCHAR Number[64];           // 160
    WCHAR Text288[64];          // 288
    WCHAR Text416[80];          // 416
    WCHAR NumberLocation[80];   // 576     shown under the name if there is nothing better
    WCHAR Text736[64];          // 736
    WCHAR ForwardedFrom[64];    // 864
    WCHAR Text992[80];          // 992
    WCHAR Text1152[80];         // 1152
    WCHAR NumberLabel[40];      // 1312    which number of the contact it is
    WCHAR PicturePath[260];     // 1392
    WCHAR Text1912[260];        // 1912
    DWORD Values2432[3];        // 2432
    PhoneContactId Contact;     // 2444
    int NumberType;             // 2456    number for NumberLabel
    WCHAR RingtonePath[260];    // 2460
    FILETIME StartTime;         // 2980
    FILETIME EndTime;           // 2988
    FILETIME Time2996;          // 2996
    FILETIME Time3004;          // 3004
    DWORD HasConnectTime;       // 3012    see ConnectTime
    PhoneCallState State;       // 3016
    PhoneCallEndReason EndReason; // 3020
    DWORD Direction;            // 3024
    DWORD Value3028;            // 3028
    DWORD Value3032;            // 3032
    PhoneCallerIdState CallerId; // 3036
    DWORD RecordingState;       // 3040
    PhoneCallId Id;             // 3044
    PhoneCallId Conference;     // 3048    0: in none
    DWORD Value3052;            // 3052
    DWORD Flags;                // 3056
    GUID Line;                  // 3060
    DWORD Values3076[2];        // 3076
    WCHAR Text3084[80];         // 3084
    PhoneCallKind Kind;         // 3244
    PhoneUpgradeState Upgrade;  // 3248
    DWORD BlockState;           // 3252    3: does not ring
    WCHAR BlockText[131];       // 3256
    WCHAR Text3518[129];        // 3518
    DWORD AudioCodec;           // 3776    3: VoLTE, 7 to 18: the codecs of the SIM settings
    DWORD VideoPreconditions;   // 3780    bit 0
    DWORD VideoQuality;         // 3784
    DWORD VideoCapabilities;    // 3788    bits 0 to 3
    DWORD VideoRequest;         // 3792    1: the other side asks for video, 2: this side does
    DWORD VideoRequestResult;   // 3796
    DWORD Value3800;            // 3800
    DWORD Value3804;            // 3804
    DWORD Value3808;            // 3808
    DWORD Values3812[8];        // 3812
    WCHAR Text3844[128];        // 3844
    WCHAR Text4100[128];        // 4100
    WCHAR OriginLocation[100];  // 4356    what the caller ID app said
    WCHAR OriginCategory[80];   // 4556
    WCHAR OriginDescription[128]; // 4716
    DWORD Value4972;            // 4972
    WCHAR Text4976[132];        // 4976
    DWORD IsNetworkConference;  // 5240    a conference that the network holds in one call
    DWORD Value5244;            // 5244
    PhoneCallTransferState Transfer; // 5248
    WCHAR Text5252[256];        // 5252
    DWORD IsRemotelyHeld;       // 5764
    FILETIME ConnectTime;       // 5768
    DWORD IsConferenceParticipant; // 5776
    DWORD Value5780;            // 5780
    WCHAR Text5784[257];        // 5784
    WCHAR ReceivedText[139];    // 6298    of a real-time text call
    DWORD Value6576;            // 6576
    DWORD Value6580;            // 6580
    DWORD Value6584;            // 6584
    DWORD Value6588;            // 6588
    DWORD RealTimeTextState;    // 6592    3: the other side turned the call into a real-time text call
};
static_assert(sizeof(PhoneCallInfo) == 6596, "PhoneCallInfo");
static_assert(offsetof(PhoneCallInfo, State) == 3016, "PhoneCallInfo::State");
static_assert(offsetof(PhoneCallInfo, Id) == 3044, "PhoneCallInfo::Id");
static_assert(offsetof(PhoneCallInfo, Line) == 3060, "PhoneCallInfo::Line");
static_assert(offsetof(PhoneCallInfo, Kind) == 3244, "PhoneCallInfo::Kind");
static_assert(offsetof(PhoneCallInfo, AudioCodec) == 3776, "PhoneCallInfo::AudioCodec");
static_assert(offsetof(PhoneCallInfo, Value4972) == 4972, "PhoneCallInfo::Value4972");
static_assert(offsetof(PhoneCallInfo, Transfer) == 5248, "PhoneCallInfo::Transfer");
static_assert(offsetof(PhoneCallInfo, IsRemotelyHeld) == 5764, "PhoneCallInfo::IsRemotelyHeld");
static_assert(offsetof(PhoneCallInfo, ReceivedText) == 6298, "PhoneCallInfo::ReceivedText");
static_assert(offsetof(PhoneCallInfo, Value6576) == 6576, "PhoneCallInfo::Value6576");

//
// PH_PROVIDERLINEINFO
//
struct PhoneLineInfo
{
    WCHAR VoicemailNumber[64];  // 0
    WCHAR PhoneNumber[64];      // 128
    GUID Id;                    // 256
    int VoicemailCount;         // 272
    int ForwardingOn;           // 276
    WCHAR ForwardingNumber[64]; // 280
    int VoicemailSetUp;         // 408
    int VoicemailConnection;    // 412
    WCHAR Text416[260];         // 416
    WCHAR Text936[260];         // 936
    int Color;                  // 1456
    GUID Type;                  // 1460
    int Value1476;              // 1476
    WCHAR Text1480[128];        // 1480
    int SimSlot;                // 1736
    int Value1740[3];           // 1740
    int Value1752;              // 1752
};
static_assert(sizeof(PhoneLineInfo) == 1756, "PhoneLineInfo");
static_assert(offsetof(PhoneLineInfo, SimSlot) == 1736, "PhoneLineInfo::SimSlot");

//
// PH_PROVIDERLINESERVICEINFO
//
struct PhoneLineServiceInfo
{
    WCHAR Operator[64];         // 0
    WCHAR Country[4];           // 128
    int SignalStrength;         // 136
    int SystemType;             // 140
    int Registration;           // 144     0 off, 1 no network, 2 registered, 3 roaming
    int Technology;             // 148
    BYTE Unknown152[148];       // 152
    int SupportsHold;           // 300     0: Flash is shown instead of Hold
    int Capabilities;           // 304
    int Values308[2];           // 308
};
static_assert(sizeof(PhoneLineServiceInfo) == 316, "PhoneLineServiceInfo");
static_assert(offsetof(PhoneLineServiceInfo, SupportsHold) == 300, "PhoneLineServiceInfo::SupportsHold");

const int LineCapabilitySeveralSims = 0x80;

struct PhoneCallCounts
{
    DWORD Values[12];           // 48 bytes. 7: calls besides the incoming one
};

//
// Numbers of PhoneGetAvailableActions
//
enum PhoneAction : UINT
{
    PhoneActionDial = 0,
    PhoneActionHold = 1,
    PhoneActionResume = 2,
    PhoneActionFlash = 3,
    PhoneActionMute = 4,
    PhoneActionUnmute = 5,
    PhoneActionSpeakerOn = 6,
    PhoneActionSpeakerOff = 7,
    PhoneActionSwap = 8,
    PhoneActionPrivate = 9,
    PhoneActionConference = 10,
    PhoneActionBluetoothOn = 11,
    PhoneActionBluetoothOff = 12,
    PhoneActionEnd = 13,
    PhoneAction14 = 14,
    PhoneActionAnswer = 15,
    PhoneActionReject = 16,
    PhoneActionAnswerAndEnd = 17,
    PhoneActionDropFromConference = 21,
    PhoneActionLocalVideoOff = 22,
    PhoneActionLocalVideoOn = 23,
    PhoneActionAddVideo = 24,
    PhoneActionDropVideo = 25,
    PhoneActionAcceptVideo = 26,
    PhoneActionRejectVideo = 27,
    PhoneActionPauseVideo = 28,
    PhoneActionStartRecording = 29,
    PhoneActionPauseRecording = 30,
    PhoneActionTransfer = 32,
    PhoneActionUpgradeToRealTimeText = 35,
    PhoneActionDowngradeFromRealTimeText = 36,
    PhoneActionCount = 39,
};

struct PhoneAcceptParameters
{
    PhoneCallId Call;
    DWORD Kind;
    DWORD RealTimeText;         // 0 no, 1 yes, 2 as the caller asks
    DWORD EndActiveCall;
};
static_assert(sizeof(PhoneAcceptParameters) == 16, "PhoneAcceptParameters");

struct PhoneDropAcceptParameters
{
    PhoneCallId ActiveCall;     // 0: the one there is
    PhoneCallId IncomingCall;
    DWORD Value8;
    DWORD Kind;
};
static_assert(sizeof(PhoneDropAcceptParameters) == 16, "PhoneDropAcceptParameters");

struct PhoneNotifyData
{
    DWORD Event;
    GUID Line;
    DWORD Value;
};
static_assert(sizeof(PhoneNotifyData) == 24, "PhoneNotifyData");

//
// The object of PhoneNotificationHelper_CreateInstance and what it calls
//
struct IPhoneNotificationSink : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPhoneChange(const PhoneNotifyData *data) = 0; // 3
};

struct IPhoneNotificationHelper : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Advise(int event) = 0;    // 3
    virtual HRESULT STDMETHODCALLTYPE Unadvise(int event) = 0;  // 4
    virtual void STDMETHODCALLTYPE Shutdown() = 0;              // 5
};

//
// The object of CreateBrandingInfo. The texts belong to it, a null pointer means there is none.
//
struct IBrandingInfo : IUnknown
{
    virtual PCWSTR STDMETHODCALLTYPE GetText() = 0;             // 3
    virtual PCWSTR STDMETHODCALLTYPE GetLogo() = 0;             // 4
    virtual void STDMETHODCALLTYPE Slot5() = 0;
    virtual void STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Initialize(int place, const PhoneLineInfo *line,
                                                 const PhoneLineServiceInfo *service, BOOL severalLines) = 0; // 7
};

const int BrandingPlaceCall = 1;
const int BrandingPlaceIncomingCall = 3;

extern "C"
{
//
// PhoneOm.dll
//
HRESULT STDAPICALLTYPE PhoneAPIInitialize();
HRESULT STDAPICALLTYPE PhoneAPIUninitialize();
HRESULT STDAPICALLTYPE PhoneWaitForAPIReady(DWORD milliseconds);
HRESULT STDAPICALLTYPE PhoneNotificationHelper_CreateInstance(IPhoneNotificationSink *sink,
                                                              IPhoneNotificationHelper **helper);
HRESULT STDAPICALLTYPE RetrieveSystemNotificationCallbackPayload(PCWSTR id, PWSTR *arguments, void **input,
                                                                 ULONG *count);

HRESULT STDAPICALLTYPE PhoneGetState(PhoneCallInfo **calls, UINT *count, PhoneCallCounts *counts);
HRESULT STDAPICALLTYPE PhoneGetCallInfo(const PhoneCallId *call, PhoneCallInfo *info);
HRESULT STDAPICALLTYPE PhoneGetCallCounts(PhoneCallCounts *counts);
HRESULT STDAPICALLTYPE PhoneGetCallsInConference(const PhoneCallId *conference, PhoneCallInfo **calls, UINT *count);
void STDAPICALLTYPE PhoneFreeCallInfo(PhoneCallInfo *calls, UINT count);
HRESULT STDAPICALLTYPE PhoneGetAvailableActions(const PhoneCallId *call, int *actions, UINT *count);

HRESULT STDAPICALLTYPE PhoneAcceptIncomingEx(const PhoneAcceptParameters *parameters);
HRESULT STDAPICALLTYPE PhoneDropAcceptEx(const PhoneDropAcceptParameters *parameters);
HRESULT STDAPICALLTYPE PhoneRejectIncoming(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneEnd(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneSetHold(const PhoneCallId *call, BOOL hold);
HRESULT STDAPICALLTYPE PhoneSwap(const PhoneCallId *active, const PhoneCallId *held);
HRESULT STDAPICALLTYPE PhoneConference(const PhoneCallId *active, const PhoneCallId *held);
HRESULT STDAPICALLTYPE PhonePrivate(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneFlash(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneExplicitCallTransfer(const GUID *line);
HRESULT STDAPICALLTYPE PhoneReinitiateCallerIdLookup(const PhoneCallId *call);

HRESULT STDAPICALLTYPE PhoneSendDTMF(const PhoneCallId *call, UINT_PTR tone, UINT_PTR length);
HRESULT STDAPICALLTYPE PhoneSendDTMFStart(const PhoneCallId *call, UINT_PTR tone, UINT_PTR option);
HRESULT STDAPICALLTYPE PhoneSendDTMFStop(const PhoneCallId *call, UINT_PTR tone);
BOOL STDAPICALLTYPE PhoneIsDtmfWaitPending(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneExecutePendingDtmfWait();

HRESULT STDAPICALLTYPE PhoneAddVideo(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneDropVideo(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneAcceptVideo(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneRejectVideo(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneSetLocalVideo(const PhoneCallId *call, int on);
HRESULT STDAPICALLTYPE PhoneSetVideoPaused(const PhoneCallId *call, int paused);
HRESULT STDAPICALLTYPE PhoneGetPreferredCallUpgradeLine(GUID *line);
HRESULT STDAPICALLTYPE PhoneInitiateCallUpgrade(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneConfirmNonSeamlessUpgrade(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneCancelNonSeamlessUpgrade(const PhoneCallId *call);

HRESULT STDAPICALLTYPE PhoneAcceptUpgradingRealTimeTextCall(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneUpgradeToRealTimeTextCall(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneDowngradeFromRealTimeTextCall(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhoneSendRealTimeTextData(const PhoneCallId *call, PCWSTR text);

HRESULT STDAPICALLTYPE PhoneStartRecording(const PhoneCallId *call);
HRESULT STDAPICALLTYPE PhonePauseRecording(const PhoneCallId *call);

HRESULT STDAPICALLTYPE PhoneSetMute(BOOL on);
HRESULT STDAPICALLTYPE PhoneSetSpeaker(BOOL on);
HRESULT STDAPICALLTYPE PhoneEnableBluetoothHandsFree(BOOL on);
HRESULT STDAPICALLTYPE PhoneGetBluetoothHandsFreeState(int *state);
HRESULT STDAPICALLTYPE PhoneGetWiredHeadsetState(int *state);

HRESULT STDAPICALLTYPE PhoneGetLinesEx(DWORD capabilities, GUID **lines, UINT *count);
HRESULT STDAPICALLTYPE PhoneGetProviderLineInfo(const GUID *line, PhoneLineInfo *info);
HRESULT STDAPICALLTYPE PhoneGetProviderLineServiceInfo(const GUID *line, PhoneLineServiceInfo *info);
HRESULT STDAPICALLTYPE PhoneGetCellularApiComponentInfo(const GUID *line, void *info);
HRESULT STDAPICALLTYPE PhoneSetForegroundLine(const GUID *line);
HRESULT STDAPICALLTYPE PhoneRefreshEcbmState();
HRESULT STDAPICALLTYPE PhoneGetNetworkAlert(PWSTR text, UINT size);
BOOL STDAPICALLTYPE PhoneIsEmergencyNumber(PCWSTR number);

//
// PhoneUtil.dll
//
HRESULT STDAPICALLTYPE CreateBrandingInfo(IBrandingInfo **branding);
HRESULT STDAPICALLTYPE GetDisplayNumberWithLeftToRightMarker(PCWSTR number, PWSTR text, size_t size);
HRESULT STDAPICALLTYPE GetDisplayNameFromCallInformation(PCWSTR name, PCWSTR number, DWORD callerId, PWSTR text,
                                                         size_t size);
}

//
// The caller ID state as GetDisplayNameFromCallInformation wants it
//
inline DWORD CallerIdFlags(DWORD callerId)
{
    return (callerId & 3) << 10;
}
