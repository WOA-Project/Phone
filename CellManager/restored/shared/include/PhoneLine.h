/*++

Module Name:

    PhoneLine.h

Abstract:

    What the phone service and its line providers expect of each other. The interface ids
    never changed, the methods and structures behind them did:

      Old       the providers of 19043 and 19564; the service up to 25163
      Late      the service of 25227 and of 25300: the old structures, but the line can report
                less, see LateLineHost
      Middle    the service of 25346 to 29648 (and updates of 26100 and 28000 until
                26100.8972 and 28000.2179). In 25346 without OnAssociatedDevicesChanged, see
                EarlyMidLineHost
      Reduced   the service of 26100.9278, 28000.2804, and from 29667 on

    A service from 20150 on calls three more methods of a line, see WideLineInterface.

    Sources: the method tables and structure sizes in PhoneService.dll and
    PhoneProviders.dll of the builds named.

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
static const GUID IID_CellularFactory = {
    0x85fa6a70, 0x4f13, 0x49a5, {0xa4, 0x40, 0x31, 0x89, 0xfb, 0x53, 0x28, 0x36}};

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

    //
    // PhoneLine::OnConfigurationChanged in build 23595 tests the first
    // DWORD before reading each property. A set bit with an empty value
    // clears that property. An absent bit leaves the old value intact.
    //
    enum Field : DWORD
    {
        PhoneNumber      = 0x000001,
        Color            = 0x000002,
        ForwardingOn     = 0x000004,
        Value32          = 0x000008,
        ForwardingNumber = 0x000010,
        Text27           = 0x000020,
        Text29           = 0x000040,
        LineName         = 0x000080,
        Value37          = 0x000800,
        VoicemailNumber  = 0x001000,
        Value43          = 0x002000,
        Country          = 0x004000,
        Value50          = 0x100000
    };

    DWORD Fields() const
    {
        DWORD fields;
        CopyMemory(&fields, Data, sizeof(fields));
        return fields;
    }
};

static_assert(sizeof(OldLineConfig) == 5064, "OldLineConfig");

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

struct MidLineHostStart : IUnknown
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
};

template <bool WithDevices> struct MidLineHostDevices : MidLineHostStart
{
};

template <> struct MidLineHostDevices<true> : MidLineHostStart
{
    virtual HRESULT STDMETHODCALLTYPE
    OnAssociatedDevicesChanged(const MidCallUpdate *updates,
                               UINT count) = 0; // 8
};

//
// Without the devices, in 25346, all numbers from here on are one less.
//
template <bool WithDevices> struct AnyMidLineHost : MidLineHostDevices<WithDevices>
{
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

using MidLineHost = AnyMidLineHost<true>;
using EarlyMidLineHost = AnyMidLineHost<false>;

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

//
// The host in 25227 (28 entries) and 25300 (27). Each base adds its entries behind those before,
// so the numbers are those of 25227. From 25300 on they are one less behind the service codes.
//
struct LateLineHostStart : IUnknown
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
    OnVoicemailCountChanged(int a,
                            int b,
                            LPCWSTR c) = 0; // 14
};

template <bool WithServiceCodes> struct LateLineHostCodes : LateLineHostStart
{
};

template <> struct LateLineHostCodes<true> : LateLineHostStart
{
    virtual HRESULT STDMETHODCALLTYPE
    OnServiceCodeExecutionComplete(IUnknown *result,
                                   int show) = 0; // 15
};

template <bool WithServiceCodes> struct LateLineHost : LateLineHostCodes<WithServiceCodes>
{
    virtual HRESULT STDMETHODCALLTYPE
    OnToneNotification(int tone,
                       LPCWSTR digits,
                       int on,
                       int off) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE
    OnComponentsChanged() = 0; // 17
    virtual HRESULT STDMETHODCALLTYPE
    OnAsyncApiCompleted(int a,
                        int b) = 0; // 18
    virtual HRESULT STDMETHODCALLTYPE
    OnDetermineContactRemoteInfoComplete(LPCWSTR a,
                                         UINT64 b) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE
    OnDetermineCallUpgradeSupportLevelComplete(int a,
                                               UINT64 b) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    EndUpgradeOriginationCall(const GUID *id) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    CancelUpgrade(const GUID *id) = 0; // 22
    virtual HRESULT STDMETHODCALLTYPE
    OnCallMovedToLine(const DWORD *callId) = 0; // 23
    virtual HRESULT STDMETHODCALLTYPE
    OnWiFiCallingDisabled() = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE
    OnWifiCallDropWarning() = 0; // 25
    virtual HRESULT STDMETHODCALLTYPE
    UpdateLineSecurityPolicy(int policy) = 0; // 26
    virtual HRESULT STDMETHODCALLTYPE
    OnBluetoothHandsFreeDeviceStateChanged(int a,
                                           int b,
                                           int c) = 0; // 27
};

using NoMailboxLineHost = LateLineHost<true>;
using NoCodesLineHost = LateLineHost<false>;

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
    virtual HRESULT STDMETHODCALLTYPE
    IsLineSecuritySupported(BOOL *supported) = 0; // 23
};

//
// The line as the services of 20150 to 29648 call it. Only AcceptIncoming differs: since 25346 it
// names an audio device.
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
// What a dialled service code asks for.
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
    Reserved14() = 0;
    virtual void
    Reserved15() = 0;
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
                   const void *participants,
                   OPERATION op) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE
    PauseRecording(const DWORD *callId,
                   OPERATION op) = 0; // 21
    virtual HRESULT STDMETHODCALLTYPE
    FinishRecording(const DWORD *callId,
                    OPERATION op) = 0; // 22
    virtual HRESULT STDMETHODCALLTYPE
    GetRecordingState(int *state,
                      DWORD *callId) = 0; // 23
    virtual HRESULT STDMETHODCALLTYPE
    GetVideoCapabilitySharingSettings(int *on,
                                      UINT *second) = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE
    SetVideoCapabilitySharingSettings(UINT on) = 0; // 25
    virtual HRESULT STDMETHODCALLTYPE
    ExplicitCallTransfer(OPERATION op) = 0; // 26
};

//
// Voicemail that is read on the phone. Before 25227 the service used it.
//
struct OldVoicemailLine : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    ActivateVisualVoicemail() = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE
    DeactivateVisualVoicemail() = 0; // 4
    virtual HRESULT STDMETHODCALLTYPE
    GetVoicemailAccessorCreationParams(GUID *classId,
                                       LPWSTR text,
                                       UINT size) = 0; // 5
    virtual HRESULT STDMETHODCALLTYPE
    StartVoicemailSync(DWORD reason) = 0; // 6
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
    GetVideoCapabilityPublisher(IUnknown **publisher) = 0; // 5
};

//
// The same in all builds.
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
