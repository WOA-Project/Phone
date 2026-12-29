/*++

Module Name:

    CallAudio.h

Abstract:

    What a line provider asks the phone service about the sound of cellular calls. Services since
    25300 only pretend to do it. The names are those of the originals in 23595.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "LineShim.h"
#include "TelephonyControl.h"
#include "WorkQueue.h"
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

//
// Interfaces between the phone service and its line providers
//
const IID IID_CellularAudioRouting = {0xe784e2bc, 0x21e3, 0x4063, {0xac, 0xfd, 0x5d, 0x39, 0x4e, 0x22, 0xbb, 0xd7}};

enum CellularAudioType
{
    CellularAudioNone = 0,
    CellularAudioCircuitSwitched = 1,
    CellularAudioLte = 2,
    CellularAudioWlan = 4
};

const ULONG CellularAudioCapabilityHold = 1;
const ULONG CellularAudioCapabilityRecording = 2;
const int CallRecordingUnavailable = 1;

struct CellularMuteStateChangeListener : IUnknown
{
    virtual void STDMETHODCALLTYPE OnMuteStateChanged(ULONG executor, BOOL muted) = 0; // 3
};

struct CellularAudioCapabilitiesCallback : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnCellularAudioCapabilitiesRetrieved(ULONG capabilities) = 0; // 3
};

struct CellularAudioRouting : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE InitializeAudioDeviceAndEndpointChangeWatchers() = 0;               // 3
    virtual HRESULT STDMETHODCALLTYPE UninitializeAudioDeviceAndEndpointChangeWatchers() = 0;             // 4
    virtual HRESULT STDMETHODCALLTYPE InitializeForExecutor(ULONG executor,
                                                            CellularMuteStateChangeListener *listener) = 0; // 5
    virtual void STDMETHODCALLTYPE UninitializeForExecutor(ULONG executor) = 0;                           // 6
    virtual HRESULT STDMETHODCALLTYPE GetCellularAudioCapabilities(CellularAudioCapabilitiesCallback *callback) = 0; // 7
    virtual HRESULT STDMETHODCALLTYPE EnableCellularAudio(ULONG executor, ULONG type, BOOL active) = 0;   // 8
    virtual HRESULT STDMETHODCALLTYPE DisableAndEnableCellularAudio(ULONG disable, ULONG enable, ULONG type,
                                                                    BOOL active) = 0;                     // 9
    virtual HRESULT STDMETHODCALLTYPE EnableCellularProviderChange(ULONG executor, ULONG type, ULONG operation) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE SwitchCellularAudioProvider(ULONG executor, ULONG from, ULONG to) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE MuteCellularAudio(ULONG executor, BOOL mute) = 0;                   // 12
    virtual HRESULT STDMETHODCALLTYPE StartRecording(ULONG executor, int direction, const void *started,
                                                     const void *names) = 0;                              // 13
    virtual HRESULT STDMETHODCALLTYPE PauseRecording(ULONG executor) = 0;                                 // 14
    virtual HRESULT STDMETHODCALLTYPE FinishRecording(ULONG executor) = 0;                                // 15
    virtual HRESULT STDMETHODCALLTYPE GetRecordingState(ULONG executor, int *state) = 0;                  // 16
    virtual HRESULT STDMETHODCALLTYPE RegisterForRecordingStateChanges(IUnknown *listener) = 0;           // 17
    virtual HRESULT STDMETHODCALLTYPE UnregisterForRecordingStateChanges() = 0;                           // 18
    virtual HRESULT STDMETHODCALLTYPE OnRecordingApplicationChange(const void *list) = 0;                 // 19
    virtual HRESULT STDMETHODCALLTYPE GetRecordingApplications(int *supported, int *chosen, LPWSTR preferred,
                                                               UINT size, void *list) = 0;                // 20
    virtual HRESULT STDMETHODCALLTYPE SetRecordingApplication(LPCWSTR family) = 0;                        // 21
};

//
// IProviderAudioRoutingFactory. The reduced service has lost the first function.
//
struct ProviderAudioRoutingFactory : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetCellularAudioRoutingInstance(CellularAudioRouting **routing) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE GetVoipAudioRoutingInstance(IUnknown **routing) = 0;                 // 4
};

struct ReducedProviderAudioRoutingFactory : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetVoipAudioRoutingInstance(IUnknown **routing) = 0; // 3
};

// CallAudio.cpp
HRESULT CreateAudioFactory(ServiceShape shape, IUnknown *serviceFactory, IUnknown **factory);
