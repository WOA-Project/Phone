/*++

Module Name:

    Interfaces.h

Abstract:

    Interfaces between the phone service and its line providers, as recovered from the binaries.
    The provider side ("Old") is build 19564, the last one with a complete cellular provider.
    The service exists in three layouts, which share their interface ids:
      Full      19564 to 22621                                      same as the provider
      Middle    26100.1 to 26100.8972, 28000.1516 to 28000.2179     voicemail, codes and tones
                removed ("Mid")
      Reduced   26100.9278, 28000.2804 and later, 29712             upgrades, conferences and more
                removed ("New")

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

//
// Opaque value returned through a host callback when a request completes.
//
typedef UINT64 OPERATION;

static const GUID IID_LineFactory = {
    0xd2bce917, 0x37ff, 0x48b7, {0xae, 0x00, 0x4e, 0xd7, 0xca, 0xd3, 0x8b, 0x2c}};
static const GUID IID_PhoneLine = {
    0xd3f351e4, 0xd0f1, 0x4736, {0xb9, 0x83, 0x71, 0x6d, 0x70, 0x64, 0xf3, 0x9a}};
static const GUID IID_MultiCall = {
    0x86232ad9, 0x3abc, 0x4f22, {0x9a, 0x59, 0x06, 0xb6, 0xd4, 0x82, 0x18, 0xc7}};
static const GUID IID_LineSettings = {
    0x94b6a9fd, 0x137e, 0x4465, {0x87, 0x2e, 0x66, 0x87, 0x32, 0x8e, 0xcb, 0xe8}};
static const GUID IID_CellularLine = {
    0x5267e0ae, 0xe104, 0x445c, {0xa8, 0x34, 0x09, 0x8e, 0x46, 0xa9, 0x28, 0xce}};
static const GUID IID_VoicemailLine = {
    0x89ce802a, 0x84e9, 0x4d7f, {0x90, 0x28, 0xd4, 0x9e, 0x88, 0x82, 0x6d, 0x22}};
static const GUID IID_VideoLine = {
    0x61c65785, 0x0b91, 0x4de0, {0xb5, 0x98, 0x20, 0x77, 0xca, 0xd3, 0x81, 0x80}};
//
// The provider asks the audio object for this one for every line, and drops the line without it.
//
static const GUID IID_CellularAudioRouting = {
    0xe784e2bc, 0x21e3, 0x4063, {0xac, 0xfd, 0x5d, 0x39, 0x4e, 0x22, 0xbb, 0xd7}};
static const GUID IID_CellularFactory = {
    0x85fa6a70, 0x4f13, 0x49a5, {0xa4, 0x40, 0x31, 0x89, 0xfb, 0x53, 0x28, 0x36}};
static const GUID CLSID_CellularLineFactory = {
    0xceec07ce, 0xcde4, 0x4b1b, {0xba, 0x82, 0xe3, 0x69, 0x10, 0xd1, 0xc4, 0x65}};

//
// Structures
//

struct OldCallUpdate
{
    BYTE Data[3888];
};

struct MidCallUpdate
{
    BYTE Data[3904];
};

struct NewCallUpdate
{
    BYTE Data[3584];
};

struct OldLineConfig
{
    BYTE Data[5064];
};

struct MidLineConfig
{
    BYTE Data[4936];
};

struct NewLineConfig
{
    BYTE Data[4796];
};

//
// One entry of the emergency number list of the cellular API. Entries follow an 8 byte header.
//
struct EmergencyNumber
{
    DWORD Reserved;
    DWORD Flags; // 8: the number text is valid
    DWORD Reserved2[3];
    WCHAR Number[8];
};

struct EmergencyNumberList
{
    DWORD Size;
    DWORD Count;
    EmergencyNumber Entries[1];
};

//
// Line and factory
//

struct NewLineHost : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    CreatePhoneCall(DWORD *callId) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    OnAlertText(LPCWSTR text) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    OperationComplete(HRESULT result,
                      OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    OnCallsChanged(const NewCallUpdate *updates,
                   UINT count) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    OnVoipAppCallStateChanged(const NewCallUpdate *updates,
                              UINT count) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    OnAssociatedDevicesChanged(const NewCallUpdate *updates,
                               UINT count) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    OnLineStateChanged(int serviceOn,
                       int p2,
                       int p4,
                       int p5,
                       int p6,
                       int p7,
                       int p8,
                       int p9) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    OnRegistrationInfoChanged(LPCWSTR a,
                              LPCWSTR b,
                              LPCWSTR c,
                              LPCWSTR d,
                              int e,
                              int f,
                              int g,
                              int *h) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    OnLockInfoChanged(const void *info) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    OnSignalStrengthChanged(int strength) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    OnConfigurationChanged(const NewLineConfig *config) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    OnComponentsChanged() = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    OnAsyncApiCompleted(int a,
                        int b) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    OnCallMovedToLine(const DWORD *callId) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    OnWifiCallDropWarning() = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    UpdateLineSecurityPolicy(int policy) = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    OnBluetoothHandsFreeDeviceStateChanged(int a,
                                           int b,
                                           int c) = 0; // 19
};

struct MidLineHost : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    CreatePhoneCall(DWORD *callId) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    OnAlertText(LPCWSTR text) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    OperationComplete(HRESULT result,
                      OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    OnCallsChanged(const MidCallUpdate *updates,
                   UINT count) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    OnVoipAppCallStateChanged(const MidCallUpdate *updates,
                              UINT count) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    OnAssociatedDevicesChanged(const MidCallUpdate *updates,
                               UINT count) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    OnLineStateChanged(int serviceOn,
                       int p2,
                       int p3,
                       int p4,
                       int p5,
                       int p6,
                       int p7,
                       int p8,
                       int p9) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    OnRegistrationInfoChanged(LPCWSTR a,
                              LPCWSTR b,
                              LPCWSTR c,
                              LPCWSTR d,
                              int e,
                              int f,
                              int g,
                              int *h) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    OnLockInfoChanged(const void *info) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    OnSignalStrengthChanged(int strength) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    OnConfigurationChanged(const MidLineConfig *config) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    OnComponentsChanged() = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    OnAsyncApiCompleted(int a,
                        int b) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    OnDetermineContactRemoteInfoComplete(LPCWSTR a,
                                         UINT64 b) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    OnDetermineCallUpgradeSupportLevelComplete(int a,
                                               UINT64 b) = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    EndUpgradeOriginationCall(const GUID *id) = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    CancelUpgrade(const GUID *id) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    OnCallMovedToLine(const DWORD *callId) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    OnWiFiCallingDisabled() = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    OnWifiCallDropWarning() = 0; // 22
    virtual HRESULT STDMETHODCALLTYPE
    UpdateLineSecurityPolicy(int policy) = 0; // 23
    virtual HRESULT STDMETHODCALLTYPE
    OnBluetoothHandsFreeDeviceStateChanged(int a,
                                           int b,
                                           int c) = 0; // 24
};

struct OldLineHost : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    CreatePhoneCall(DWORD *callId) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    OnAlertText(LPCWSTR text) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    OperationComplete(HRESULT result,
                      OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    OnCallsChanged(const OldCallUpdate *updates,
                   UINT count) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    OnVoipAppCallStateChanged(const OldCallUpdate *updates,
                              UINT count) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    OnLineStateChanged(int serviceOn,
                       int p2,
                       int p3,
                       int p4,
                       int p5,
                       int p6,
                       int p7,
                       int p8,
                       int p9) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    OnRegistrationInfoChanged(LPCWSTR a,
                              LPCWSTR b,
                              LPCWSTR c,
                              LPCWSTR d,
                              int e,
                              int f,
                              int g,
                              int *h) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    OnLockInfoChanged(const void *info) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    OnSignalStrengthChanged(int strength) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    OnConfigurationChanged(const OldLineConfig *config) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    OnVoicemailProvisioningChanged(int state) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    OnVoicemailConnectivityChanged(int state) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    OnVoicemailCountChanged(int a,
                            int b,
                            LPCWSTR c) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    OnServiceCodeExecutionComplete(IUnknown *result,
                                   int show) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    OnToneNotification(int tone,
                       LPCWSTR digits,
                       int on,
                       int off) = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    OnComponentsChanged() = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    OnAsyncApiCompleted(int a,
                        int b) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    OnDetermineContactRemoteInfoComplete(LPCWSTR a,
                                         UINT64 b) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    OnDetermineCallUpgradeSupportLevelComplete(int a,
                                               UINT64 b) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    EndUpgradeOriginationCall(const GUID *id) = 0; // 22
    virtual HRESULT STDMETHODCALLTYPE
    CancelUpgrade(const GUID *id) = 0; // 23
    virtual HRESULT STDMETHODCALLTYPE
    OnCallMovedToLine(const DWORD *callId) = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE
    OnWiFiCallingDisabled() = 0; // 25
    virtual HRESULT STDMETHODCALLTYPE
    OnWifiCallDropWarning() = 0; // 26
    virtual HRESULT STDMETHODCALLTYPE
    UpdateLineSecurityPolicy(int policy) = 0; // 27
    virtual HRESULT STDMETHODCALLTYPE
    OnBluetoothHandsFreeDeviceStateChanged(int a,
                                           int b,
                                           int c) = 0; // 28
};

struct NewLine : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Dial(const DWORD *callId,
         int options,
         LPCWSTR number,
         int flags,
         LPCWSTR text,
         OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    End(const DWORD *callId,
        int reason,
        OPERATION op) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    AcceptIncoming(const DWORD *callId,
                   int options,
                   LPCWSTR device,
                   OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    RejectIncoming(const DWORD *callId,
                   UINT64 reason,
                   OPERATION op) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    Hold(const DWORD *callId,
         OPERATION op) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    Unhold(const DWORD *callId,
           OPERATION op) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    SendDtmf(const DWORD *callId,
             LPCWSTR digits,
             OPERATION op) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    StartDtmf(const DWORD *callId,
              WCHAR digit,
              OPERATION op) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    StopDtmf(const DWORD *callId,
             WCHAR digit,
             OPERATION op) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    Initialize(NewLineHost *host) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    Uninitialize() = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    Mute(OPERATION op) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    Unmute(OPERATION op) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    IsServiceBlocked(DWORD *reason) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    IsLineSecuritySupported(BOOL *supported) = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    IsAppOwnershipPolicySupported(bool *supported) = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    AppOwnershipPolicyCheck(LPCWSTR a,
                            LPCWSTR b) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    GetCallControlOwnershipAppIdAndType(void *appId,
                                        DWORD *type) = 0; // 20
};

struct OldLine : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Dial(const DWORD *callId,
         int options,
         LPCWSTR number,
         int flags,
         LPCWSTR text,
         OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    End(const DWORD *callId,
        int reason,
        OPERATION op) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    AcceptIncoming(const DWORD *callId,
                   int options,
                   OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    RejectIncoming(const DWORD *callId,
                   UINT64 reason,
                   OPERATION op) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    Hold(const DWORD *callId,
         OPERATION op) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    Unhold(const DWORD *callId,
           OPERATION op) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    SendRealTimeTextData(const DWORD *callId,
                         LPCWSTR text,
                         OPERATION op) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    AcceptUpgradingRealTimeTextCall(const DWORD *callId,
                                    OPERATION op) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    UpgradeToRealTimeTextCall(const DWORD *callId,
                              OPERATION op) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    DowngradeFromRealTimeTextCall(const DWORD *callId,
                                  OPERATION op) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    SendDtmf(const DWORD *callId,
             LPCWSTR digits,
             OPERATION op) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    StartDtmf(const DWORD *callId,
              WCHAR digit,
              OPERATION op) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    StopDtmf(const DWORD *callId,
             WCHAR digit,
             OPERATION op) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    Initialize(OldLineHost *host) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    Uninitialize() = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    Mute(OPERATION op) = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    Unmute(OPERATION op) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    IsServiceBlocked(DWORD *reason) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    IsVideoChargesEnabled(BOOL *enabled) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    SetVideoChargesEnabled(BOOL enabled) = 0; // 22
};

//
// The line as the full (22000 and later) and middle services call it. Only AcceptIncoming differs
// between them.
//
template <class... Device> struct WideLineInterface : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Dial(const DWORD *callId,
         int options,
         LPCWSTR number,
         int flags,
         LPCWSTR text,
         OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    End(const DWORD *callId,
        int reason,
        OPERATION op) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    AcceptIncoming(const DWORD *callId,
                   int options,
                   Device... device,
                   OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    RejectIncoming(const DWORD *callId,
                   UINT64 reason,
                   OPERATION op) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    Hold(const DWORD *callId,
         OPERATION op) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    Unhold(const DWORD *callId,
           OPERATION op) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    SendRealTimeTextData(const DWORD *callId,
                         LPCWSTR text,
                         OPERATION op) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    AcceptUpgradingRealTimeTextCall(const DWORD *callId,
                                    OPERATION op) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    UpgradeToRealTimeTextCall(const DWORD *callId,
                              OPERATION op) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    DowngradeFromRealTimeTextCall(const DWORD *callId,
                                  OPERATION op) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    SendDtmf(const DWORD *callId,
             LPCWSTR digits,
             OPERATION op) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    StartDtmf(const DWORD *callId,
              WCHAR digit,
              OPERATION op) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    StopDtmf(const DWORD *callId,
             WCHAR digit,
             OPERATION op) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    Initialize(IUnknown *host) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    Uninitialize() = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    Mute(OPERATION op) = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    Unmute(OPERATION op) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    IsServiceBlocked(DWORD *reason) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    IsVideoChargesEnabled(BOOL *enabled) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    SetVideoChargesEnabled(BOOL enabled) = 0; // 22
    virtual HRESULT STDMETHODCALLTYPE
    IsLineSecuritySupported(BOOL *supported) = 0; // 23
    virtual HRESULT STDMETHODCALLTYPE
    IsAppOwnershipPolicySupported(bool *supported) = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE
    AppOwnershipPolicyCheck(LPCWSTR a,
                            LPCWSTR b) = 0; // 25
    virtual HRESULT STDMETHODCALLTYPE
    GetCallControlOwnershipAppIdAndType(void *appId,
                                        DWORD *type) = 0; // 26
};

struct NewMultiCall : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Swap(const DWORD *a,
         const DWORD *b,
         OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    DropActiveAcceptHeld(const DWORD *a,
                         const DWORD *b,
                         int reason,
                         OPERATION op) = 0; // 4
};

struct OldMultiCall : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Conference(const DWORD *a,
               const DWORD *b,
               OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    Private(const DWORD *a,
            OPERATION op) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    Swap(const DWORD *a,
         const DWORD *b,
         OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    DropActiveAcceptHeld(const DWORD *a,
                         const DWORD *b,
                         int reason,
                         OPERATION op) = 0; // 6
};

struct NewLineSettings : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    SetCallerId(DWORD setting,
                OPERATION op) = 0; // 3
};

struct OldLineSettings : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    SetVoicemailAddress(int kind,
                        LPCWSTR address,
                        OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    SetCallerId(DWORD setting,
                OPERATION op) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    SetCallForwarding(int on,
                      LPCWSTR number,
                      int kind,
                      OPERATION op) = 0; // 5
};

//
// What a dialled service code asks for. The parser of the old service makes it, the provider
// carries it out.
//
struct DialAction
{
    DWORD Flags; // 4: the text has something behind the last #
    DWORD Code;
    DWORD Reserved;
    DWORD Operation; // ServiceOperation
    DWORD Count;     // of Parameters
    LPCWSTR Parameters[4];
    LPCWSTR Original;
};

static_assert(sizeof(DialAction) == 64,
              "size of DialAction");

//
// Names behind a call recording, for one call or a conference.
//
struct RecordingNames
{
    DWORD Count, Reserved;
    const LPCWSTR *Numbers;
    const LPCWSTR *Names;
};

enum RecordingState
{
    RecordingIdle,
    RecordingUnavailable,
    RecordingReady,
    RecordingStarting,
    RecordingActive,
    RecordingPausing,
    RecordingPaused,
    RecordingResuming,
    RecordingFinishing
};

struct RecordingApplicationList
{
    DWORD Count;

    struct
    {
        LPWSTR Family, Name;
    } *Entries;
};

//
// The cellular extension of the old line.
//
struct OldCellularLine : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetCellularApiComponentInfo(void *info) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    ExecuteServiceCode(const DialAction *action,
                       int show) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    ExecuteInCallCommand(int command,
                         int party) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    SendUssd2Data(LPCWSTR text) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    CancelUssd2Session() = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    InitiateRetrievalOfCIDRestrictionSupport() = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    RefreshCallForwardingState() = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    ReadSimPhonebookEntry(DWORD place,
                          LPWSTR name,
                          UINT nameSize,
                          LPWSTR number,
                          UINT numberSize) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    ClearNewVoicemailCount() = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    DialEmergencyCall(const DWORD *callId,
                      LPCWSTR number,
                      int flags,
                      OPERATION op) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    ExitEmergencyCallbackMode(OPERATION op) = 0; // 13
    virtual void
    Slot14() = 0;
    virtual void
    Slot15() = 0; // InitiateSimPinOperation, InitiateDeactivatePerso
    virtual HRESULT STDMETHODCALLTYPE
    IsVoiceRoamingRestrictionActive(int *active) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    Flash(const DWORD *callId,
          LPCWSTR digits,
          OPERATION op) = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    RefreshVideoCallingSetting() = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    SetVideoCallingSetting(int on,
                           int byUser,
                           OPERATION op) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    StartRecording(const DWORD *callId,
                   int direction,
                   const FILETIME *started,
                   const RecordingNames *names,
                   OPERATION op) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    PauseRecording(const DWORD *callId,
                   OPERATION op) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    FinishRecording(const DWORD *callId,
                    OPERATION op) = 0; // 22
    virtual HRESULT STDMETHODCALLTYPE
    GetRecordingState(RecordingState *state,
                      UINT *callId) = 0; // 23
    virtual HRESULT STDMETHODCALLTYPE
    GetVideoCapabilitySharingSettings(int *on,
                                      UINT *second) = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE
    SetVideoCapabilitySharingSettings(UINT on) = 0; // 25
    virtual HRESULT STDMETHODCALLTYPE
    ExplicitCallTransfer(OPERATION op) = 0; // 26
};

struct OldVoicemailLine : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    ActivateVisualVoicemail() = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    DeactivateVisualVoicemail() = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    GetVoicemailAccessorCreationParams(GUID *clsid,
                                       LPWSTR path,
                                       UINT size) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    StartVoicemailSync(int reason) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    SaveVvmPassword(LPCWSTR password) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    IsVvmSetupComplete(int *complete) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    MarkVvmSetupComplete(int complete) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    GetSupportsLocalVvmConfig(int *supported) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    GetVisualVoicemailBranding(LPWSTR text,
                               UINT size) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    MarkDataAffinityNotificationSeen() = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    StartListeningForVisualVoicemail() = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    StopVisualVoicemail(int reason) = 0; // 14
};

struct OldVideoLine : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    DisableLocalVideo(const DWORD *callId,
                      OPERATION op) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    EnableLocalVideo(const DWORD *callId,
                     OPERATION op) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    AddVideo(const DWORD *callId,
             OPERATION op) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    DropVideo(const DWORD *callId,
              OPERATION op) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    AcceptVideo(const DWORD *callId,
                OPERATION op) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    RejectVideo(const DWORD *callId,
                OPERATION op) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    SetVideoPaused(const DWORD *callId,
                   int paused,
                   OPERATION op) = 0; // 9
};

struct NewFactoryHost : IUnknown
{
    virtual void STDMETHODCALLTYPE
    OnNewLineCreated(IUnknown *line,
                     const GUID *lineId,
                     const GUID *lineType) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    OnReleaseLine(const GUID *lineId,
                  int reason) = 0; // 4
};

struct VideoCapabilityPublisher : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    PublishCapabilityAsync(LPCWSTR number,
                           int capabilities,
                           IUnknown **action) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    UpdateCapabilitySharingAsync(int on,
                                 IUnknown **action) = 0; // 4
};

struct OldFactoryHost : IUnknown
{
    virtual void STDMETHODCALLTYPE
    OnNewLineCreated(IUnknown *line,
                     const GUID *lineId,
                     const GUID *lineType) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    OnReleaseLine(const GUID *lineId,
                  int reason) = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    GetVideoCapabilityPublisher(VideoCapabilityPublisher **publisher) = 0; // 5
};

//
// Same order in both builds. The host and the audio factory differ.
//
struct LineFactory : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Initialize(IUnknown *host,
               IUnknown *audioFactory) = 0; // 3
    virtual void STDMETHODCALLTYPE
    Shutdown() = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    GetFactorySupportedCallingExperience(void *experience) = 0; // 5
};

//
// Emergency numbers
//

struct EmergencyModeChanges : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    OnEmergencyModeChanged() = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    OnEmergencyNumberListChanged(const EmergencyNumberList *list) = 0; // 4
};

struct CellularRoot : IUnknown
{
    virtual void
    Slot3() = 0;
    virtual void
    Slot4() = 0;
    virtual void
    Slot5() = 0;
    virtual void
    Slot6() = 0;
    virtual void
    Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    RegisterEmergencyModeChanges(EmergencyModeChanges *sink) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    UnregisterEmergencyModeChanges(EmergencyModeChanges *sink) = 0; // 9
};

struct CellularApiHelper : IUnknown
{
    virtual void
    Slot3() = 0;
    virtual void
    Slot4() = 0;
    virtual void
    Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetCellularApiRoot(CellularRoot **root) = 0; // 6
};

struct CellularFactory : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetCellularApiHelper(CellularApiHelper **helper) = 0; // 3
};

//
// Cellular audio (gone from the
// new service)
//

struct AudioCapabilitiesCallback : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    OnCellularAudioCapabilitiesRetrieved(DWORD capabilities) = 0; // 3
};

struct MuteStateListener : IUnknown
{
    virtual void STDMETHODCALLTYPE
    OnMuteStateChanged(int executor,
                       int muted) = 0; // 3
};

struct RecordingStateListener : IUnknown
{
    virtual void STDMETHODCALLTYPE
    OnRecordingStateChanged() = 0; // 3
};

struct CellularAudioRouting : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    InitializeAudioDeviceAndEndpointChangeWatchers() = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    UninitializeAudioDeviceAndEndpointChangeWatchers() = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    InitializeForExecutor(UINT executor,
                          MuteStateListener *listener) = 0; // 5
    virtual void STDMETHODCALLTYPE
    UninitializeForExecutor(UINT executor) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    GetCellularAudioCapabilities(AudioCapabilitiesCallback *callback) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE
    EnableCellularAudio(UINT executor,
                        UINT type,
                        BOOL active) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE
    DisableAndEnableCellularAudio(UINT disable,
                                  UINT enable,
                                  UINT type,
                                  BOOL active) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    EnableCellularProviderChange(UINT executor,
                                 UINT type,
                                 UINT operation) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE
    SwitchCellularAudioProvider(UINT executor,
                                UINT from,
                                UINT to) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE
    MuteCellularAudio(UINT executor,
                      BOOL mute) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    StartRecording(UINT executor,
                   int direction,
                   const FILETIME *started,
                   const RecordingNames *names) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE
    PauseRecording(UINT executor) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE
    FinishRecording(UINT executor) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE
    GetRecordingState(UINT executor,
                      RecordingState *state) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    RegisterForRecordingStateChanges(RecordingStateListener *listener) = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    UnregisterForRecordingStateChanges() = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    OnRecordingApplicationChange(const RecordingApplicationList *list) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    GetRecordingApplications(int *supported,
                             int *chosen,
                             LPWSTR preferred,
                             UINT size,
                             RecordingApplicationList *list) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    SetRecordingApplication(LPCWSTR family) = 0; // 21
};

struct VoipAudioRouting : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    EnableVoipAudio(BOOL on) = 0; // 3
};

struct OldAudioFactory : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetCellularAudioRoutingInstance(CellularAudioRouting **routing) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    GetVoipAudioRoutingInstance(VoipAudioRouting **routing) = 0; // 4
};

//
// The audio factory of the middle and reduced services.
//
struct LaterAudioFactory : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    GetVoipAudioRoutingInstance(VoipAudioRouting **routing) = 0; // 3
};
