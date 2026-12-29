/*++

Module Name:

    TelephonyControl.h

Abstract:

    The class phone calls control the sound with. AudioSes.dll had it until 23595, 25300 does
    not have it any more. The phone service still asks for it. The names are those of the
    originals.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

const ULONG TelephonyTypeCount = 3; // TELEPHONY_CALLTYPE

//
// Which kind of call, and which modem connection it is on
//
struct TelephonyInstanceData
{
    ULONG Type;     // TELEPHONY_CALLTYPE
    ULONG Instance; // the provider id of the driver, equal to the executor index
};

const CLSID CLSID_TelephonyControl = {0x27f71832, 0x6815, 0x48cb, {0x90, 0x2a, 0x7a, 0x1d, 0x89, 0x1b, 0xa9, 0x62}};
const IID IID_TelephonyControl = {0xe1fd1a76, 0xd0e5, 0x4694, {0xa4, 0xa8, 0xc6, 0x31, 0x78, 0xa6, 0xc0, 0x80}};
const IID IID_TelephonyControlInternal = {0x12f0ac85, 0xd91a, 0x4950, {0x96, 0xa5, 0xe7, 0x38, 0x5e, 0xd7, 0xb7, 0xf4}};

enum TelephonyRoutingPolicy
{
    TelephonyRoutingEarpiece = 0,
    TelephonyRoutingSpeaker = 1,
    TelephonyRoutingBluetooth = 5,
    TelephonyRoutingAutomatic = 7
};

enum TelephonyState
{
    TelephonyStateEnabled = 0,
    TelephonyStateDisabled = 1
};

enum TelephonyDataFlow
{
    TelephonyDataFlowRx = 0,
    TelephonyDataFlowTx = 1,
    TelephonyDataFlowBoth = 2
};

struct TelephonyControl : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE StartSession(ULONG policy) = 0;                                      // 3
    virtual HRESULT STDMETHODCALLTYPE IsSessionStarted(BOOL *started) = 0;                                 // 4
    virtual HRESULT STDMETHODCALLTYPE EndSession() = 0;                                                    // 5
    virtual HRESULT STDMETHODCALLTYPE SetRoutingPolicy(ULONG policy) = 0;                                  // 6
    virtual HRESULT STDMETHODCALLTYPE GetRoutingPolicy(ULONG *policy) = 0;                                 // 7
    virtual HRESULT STDMETHODCALLTYPE SetCallState(const TelephonyInstanceData *data, ULONG state) = 0;    // 8
    virtual HRESULT STDMETHODCALLTYPE GetCallState(const TelephonyInstanceData *data, ULONG *state) = 0;   // 9
    virtual HRESULT STDMETHODCALLTYPE ProviderChange(const TelephonyInstanceData *data, ULONG operation) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE SetMute(const TelephonyInstanceData *data, ULONG flow, BOOL mute) = 0;  // 11
    virtual HRESULT STDMETHODCALLTYPE GetMute(const TelephonyInstanceData *data, ULONG flow, BOOL *mute) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE SetVOIPMute(BOOL mute) = 0;                                          // 13
    virtual HRESULT STDMETHODCALLTYPE GetVOIPMute(BOOL *mute) = 0;                                         // 14
    virtual HRESULT STDMETHODCALLTYPE SetVolume(float volume) = 0;                                         // 15
    virtual HRESULT STDMETHODCALLTYPE GetMaxCallInstanceCount(ULONG *count) = 0;                           // 16
    virtual HRESULT STDMETHODCALLTYPE GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data) = 0; // 17
};

//
// The same questions, without the commands that still wait
//
struct TelephonyControlInternal : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetCallStateSync(const TelephonyInstanceData *data, ULONG *state) = 0;      // 3
    virtual HRESULT STDMETHODCALLTYPE GetMuteSync(const TelephonyInstanceData *data, ULONG flow, BOOL *mute) = 0; // 4
};
