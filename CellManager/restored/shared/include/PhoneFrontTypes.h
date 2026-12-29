/*++

Module Name:

    PhoneFrontTypes.h

Abstract:

    Numbers that LineFactoryShim.dll and PhoneOm.dll share, see rpc\PhoneFront.idl.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <stddef.h>

//
// The servers of two packages can be in one process. Each has an endpoint with a name, this and the
// class id of its factory. The class id is also the object id of the binding.
//
const WCHAR FrontEndpoint[] = L"PhoneFront_";

//
// Commands for a line
//
enum FrontLineCommand : DWORD
{
    LineTransfer = 1,
    LineRefreshCallForwarding,
    LineAskCallerIdSupport,
    LineExitEmergencyMode,
    LineRefreshEmergencyMode, // shows the question again
    LineRefreshVideoCalling,
    LineSetVideoSharing,
    LineActivateVoicemail,
    LineDeactivateVoicemail,
    LineSyncVoicemail,
    LineMarkVoicemailSetUp,
    LineMarkDataNoticeSeen,
    LineForeground // the line that the branding is for, or a null GUID
};

//
// Questions about a line. The answers are numbers.
//
enum FrontLineQuestion : DWORD
{
    LineIsVoicemailSetUp = 1,
    LineSupportsVoicemailSettings,
    LineRoamingRestriction,
    LineVideoSwitchUsable,
    LineVideoSharing // two answers
};

enum FrontLineText : DWORD
{
    LineVoicemailBranding = 1,
    LineBranding,
    LineNetworkAlert, // of all lines

    //
    // Name of the operator for one place on the screen, and the path of its logo. The original numbers the places
    // from 0 to 5; one more flag says whether there are several lines.
    //
    LinePlaceText = 0x100,
    LinePlaceLogo = 0x200,
    LinePlaceSeveral = 0x10,
    LinePlaceMask = 0xf
};

enum FrontDeviceQuestion : DWORD
{
    DeviceSupportsVideoCalling = 1,
    DeviceTextCallsOn,
    DeviceTextCallsAutomatic
};

//
// PH_CHANGEEVENT of 23595, as far as the front reports them
//
enum FrontEvent : int
{
    FrontEventCalls = 2,
    FrontEventLineInfo = 8,
    FrontEventVoicemailConnection = 10,
    FrontEventError = 11,
    FrontEventVoicemailNumberSet = 13,
    FrontEventForwardingSet = 15,
    FrontEventVideoCallingSet = 23,
    FrontEventEmergencyCall = 26 // the user wants to dial one
};

enum CallVerb : DWORD
{
    VerbPrivate = 0x40,
    VerbConference = 0x80,
    VerbDisableLocalVideo = 0x8000,
    VerbEnableLocalVideo = 0x10000,
    VerbAddVideo = 0x20000,
    VerbDropVideo = 0x40000,
    VerbAcceptVideo = 0x80000,
    VerbRejectVideo = 0x100000,
    VerbSetVideoPaused = 0x200000,
    VerbTransfer = 0x2000000,
    VerbSendText = 0x4000000,
    VerbAcceptTextCall = 0x8000000,
    VerbUpgradeToTextCall = 0x10000000,
    VerbDowngradeFromTextCall = 0x20000000
};

enum RecordingRequest : DWORD
{
    RecordingRequestStart = 0x0400000,
    RecordingRequestPause = 0x0800000,
    RecordingRequestFinish = 0x1000000
};

const DWORD LookupRequestRepeat = 1; // no verb of a call has this value

//
// What the settings of a line are called in ModifyLineSetting
//
enum LineSetting : int
{
    SettingVoicemailAddress = 1,
    SettingCallForwarding = 4,
    SettingVideoCalling = 8
};

struct VoicemailAddressSetting
{
    int Kind;
    WCHAR Address[64];
};

struct CallForwardingSetting
{
    int On;
    int Kind;
    WCHAR Number[64];
};

struct VideoCallingSetting
{
    int On;
    int ByUser;
};

//
// PH_PROVIDERLINEINFO of 23595
//
struct LineInfo
{
    WCHAR VoicemailNumber[64];
    WCHAR PhoneNumber[64];
    GUID Id;
    int VoicemailCount;
    int ForwardingOn;
    WCHAR ForwardingNumber[64];
    int VoicemailSetUp;
    int VoicemailConnection;
    WCHAR Text27[260]; // named after the number of the property in the original
    WCHAR Text29[260];
    int Color;
    GUID Type;
    int Value32;
    WCHAR Text33[128];
    int Value37;
    int Value43;
    int SecurityPolicy; // not known here, 0
    int Value44;
    int Value50;
};
static_assert(sizeof(LineInfo) == 1756, "LineInfo");
static_assert(offsetof(LineInfo, Color) == 1456, "LineInfo::Color");

//
// PH_PROVIDERLINESERVICEINFO of 23595
//
struct LineServiceInfo
{
    WCHAR Operator[64];
    WCHAR Country[4];
    int SignalStrength;
    int Registration;
    int ServiceOn;
    int Technology;
    WCHAR Text12[64];
    int Value15;
    int Features; // see LineFeature
    int EmergencyMode;
    int Value16;
    int Value6;
    int Value7;
    int Capabilities;
    int Value17;
    int Value42;
};
static_assert(sizeof(LineServiceInfo) == 316, "LineServiceInfo");
static_assert(offsetof(LineServiceInfo, EmergencyMode) == 288, "LineServiceInfo::EmergencyMode");
