/*++

Module Name:

    PhoneCallAudio.h

Abstract:

    Sound of phone calls, which the audio service dropped in 25300. Recovered from 23595:

    - TelephonyControl.cpp: the class of AudioSes.dll that programs call
    - PhoneCallAudio.cpp, PhoneTopology.cpp, TelephonyController.cpp: audiosrv.dll
    - DeviceRank.cpp: ranking of devices for the roles only phones had, MMDevAPI.dll
    - DynamicRouting.cpp: ours, gets the same routing from the rules that are left

    The names are those of the originals.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "TelephonyControl.h"
#include "WorkQueue.h"
#include <initializer_list>
#include <mmdeviceapi.h>
#include <devicetopology.h>
#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

class TelephonyControllerCallInstance : public Object<IUnknown>
{
    ComPtr<IKsControl> m_control;
    TELEPHONY_CALLTYPE m_type = TELEPHONY_CALLTYPE_CIRCUITSWITCHED;
    TELEPHONY_CALLTYPE m_previousType = TELEPHONY_CALLTYPE_CIRCUITSWITCHED;
    ULONG m_instance = 0;

    HRESULT VerifyAndSetCallType(const TelephonyInstanceData& data);
    HRESULT HandleCallControl(TELEPHONY_CALLCONTROLOP operation);
    HRESULT ResetState();

public:
    static HRESULT CreateInstance(IKsControl *control, const TelephonyInstanceData& data,
                                  TelephonyControllerCallInstance **instance);
    HRESULT BeginCall(const TelephonyInstanceData& data);
    HRESULT EndCall(const TelephonyInstanceData& data);
    HRESULT ProviderChange(const TelephonyInstanceData& data, ULONG operation);
    HRESULT SetRxMute(BOOL mute);
    HRESULT GetRxMute(BOOL *mute);
    HRESULT SetTxMute(BOOL mute);
    HRESULT GetTxMute(BOOL *mute);
};

class TelephonyController : public Object<IUnknown>
{
    struct Provider
    {
        Provider *Next;
        ULONG Id;
        ComPtr<IKsControl> Control;
    };

    ComPtr<IKsControl> m_topology;
    Provider *m_providers = nullptr;
    KSTOPOLOGY_ENDPOINTIDPAIR *m_pairs = nullptr;
    ULONG m_pairCount = 0;
    KSPROPERTY_STEPPING_LONG m_volumeStepping = {};

    ~TelephonyController();
    HRESULT Initialize(IMMDeviceEnumerator *enumerator);
    HRESULT AddProvider(IMMDeviceEnumerator *enumerator, IMMDevice *device);
    HRESULT GetSupportedCellularRoutingPairs();
    HRESULT GetSupportedVolumeStepping();
    HRESULT ResetCallState();
    HRESULT ObtainKsControl(ULONG instance, IKsControl **control);
    bool IsValidEndpointPair(const KSTOPOLOGY_ENDPOINTIDPAIR& pair);

public:
    static HRESULT CreateInstance(IMMDeviceEnumerator *enumerator, TelephonyController **controller);
    HRESULT CreateCallInstance(const TelephonyInstanceData& data, TelephonyControllerCallInstance **instance);
    bool IsValidTelephonyInstance(const TelephonyInstanceData& data);
    HRESULT GetCellularRouting(KSTOPOLOGY_ENDPOINTIDPAIR *pair);
    HRESULT SetCellularRouting(const KSTOPOLOGY_ENDPOINTIDPAIR& pair);
    HRESULT SetCellularVolume(float volume);
    HRESULT GetMaxCallInstanceCount(ULONG *count);
    HRESULT GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data);
};

// TelephonyController.cpp
HRESULT GetConnectedPart(IMMDevice *device, IPart **part);

class PhoneTopology : public Object<IUnknown>
{
    enum WorkType
    {
        WorkEnable = 0,
        WorkProviderChange = 1,
        WorkHold = 2,
        WorkTxMute = 3,
        WorkRouting = 4
    };
    struct Work;

    struct Instance
    {
        Instance *Next;
        ULONG Id;
        ComPtr<TelephonyControllerCallInstance> Call;
    };

    CRITICAL_SECTION m_lock;
    ComPtr<TelephonyController> m_controller;
    ComPtr<WorkQueue> m_queue;
    Instance *m_instances = nullptr;
    float m_volume = 0;
    KSTOPOLOGY_ENDPOINTIDPAIR m_routing = {};

    PhoneTopology();
    ~PhoneTopology();
    ComPtr<TelephonyControllerCallInstance> Lookup(ULONG id);
    HRESULT AddWorkItemToQueue(WorkType type, const TelephonyInstanceData& data, BOOL value, ULONG operation = 0);
    bool GetNewestWorkItem(WorkType type, const TelephonyInstanceData& data, BOOL *value);
    HRESULT GetMute(WorkType type, const TelephonyInstanceData& data, BOOL *mute);
    HRESULT DoSetCellularEnable(const TelephonyInstanceData& data, BOOL enable);
    HRESULT DoSetCellularRxMute(const TelephonyInstanceData& data, BOOL mute);
    HRESULT DoSetCellularTxMute(const TelephonyInstanceData& data, BOOL mute);
    HRESULT DoSetProviderChange(const TelephonyInstanceData& data, ULONG operation);

public:
    static HRESULT CreateInstance(IMMDeviceEnumerator *enumerator, PhoneTopology **topology);
    HRESULT SetActiveEndpoint(EDataFlow flow, IMMDevice *device);
    HRESULT SetCellularRxVolume(float volume);
    HRESULT SetCellularEnable(const TelephonyInstanceData& data, BOOL enable);
    HRESULT GetCellularEnable(const TelephonyInstanceData& data, BOOL *enabled);
    HRESULT SetCellularProviderChange(const TelephonyInstanceData& data, ULONG operation);
    HRESULT SetCellularRxMute(const TelephonyInstanceData& data, BOOL mute);
    HRESULT GetCellularRxMute(const TelephonyInstanceData& data, BOOL *mute);
    HRESULT SetCellularTxMute(const TelephonyInstanceData& data, BOOL mute);
    HRESULT GetCellularTxMute(const TelephonyInstanceData& data, BOOL *mute);
    bool IsValidTelephonyInstance(const TelephonyInstanceData& data);
    HRESULT GetCellularEnableSync(const TelephonyInstanceData& data, BOOL *enabled);
    HRESULT GetMuteSync(const TelephonyInstanceData& data, ULONG flow, BOOL *mute);
    HRESULT GetMaxCallInstanceCount(ULONG *count);
    HRESULT GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data);
};

//
// Device roles phones had besides the public ones. The numbers mean something else now.
//
const ULONG RoleEarpiece = 4;
const ULONG RoleBluetooth = 5;
const ULONG RoleSpeaker = 6;

// DeviceRank.cpp
HRESULT FindEndpointForRole(IMMDeviceEnumerator *enumerator, EDataFlow flow, ULONG role, IMMDevice **device);

//
// Routing rules of the audio service. They belong to the process that adds them, and apply
// to every program until it removes them or ends.
//
class DynamicRouting
{
    struct AvoidRule
    {
        AvoidRule *Next;
        LONGLONG Rule;
        ULONG Flow;
        WCHAR Endpoint[128];
        bool Wanted;
    };

    ComPtr<IUnknown> m_policy;
    LONGLONG m_consoleRule = 0;
    AvoidRule *m_avoid = nullptr;

    void Avoid(ULONG flow, LPCWSTR endpoint);
    void RemoveUnwanted();

public:
    DynamicRouting() = default;
    DynamicRouting(const DynamicRouting&) = delete;
    DynamicRouting& operator=(const DynamicRouting&) = delete;
    ~DynamicRouting();
    void Initialize();
    void AddConsoleRule();
    void SetCommunicationsRole(IMMDeviceEnumerator *enumerator, ULONG role);
    void RemoveAll();
    static bool CanBeDefault(IMMDevice *device, EDataFlow flow);
};

//
// The phone call of the audio service: its session, its routing and its cellular part.
// Follows the audio devices of Windows.
//
class PhoneCallAudio : public Object<IMMNotificationClient>
{
    struct TelephonyDevice
    {
        TelephonyDevice *Next;
        WCHAR Id[1];
    };

    CRITICAL_SECTION m_lock;
    ComPtr<IMMDeviceEnumerator> m_enumerator;
    ComPtr<WorkQueue> m_queue;
    ComPtr<PhoneTopology> m_topology;
    DynamicRouting m_routing;
    TelephonyDevice *m_devices = nullptr;
    PTP_TIMER m_endTimer = nullptr;
    bool m_endTimerRunning = false;
    ULONG m_sessions = 0;
    ULONGLONG m_sessionGeneration = 1;
    ULONG m_role = eCommunications;
    float m_volume = 1.0f;
    bool m_registered = false;

    PhoneCallAudio();
    ~PhoneCallAudio();
    static void CALLBACK OnPhoneCallEndTimeout(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);
    void InitPhoneTopology();
    void ReleasePhoneTopology();
    void ForgetTelephonyDevices();
    void FindTelephonyDevices();
    void SwitchActivePhoneCallEndpoint(EDataFlow flow);
    void OnDevicesChanged(LPCWSTR removedId = nullptr);
    HRESULT DoSetPhoneCallAudioActiveEndpoint(ULONG policy);

    //
    // The caller has the lock. The three seconds after a call still count.
    //
    bool IsCallActive() const
    {
        return (m_sessions != 0) || m_endTimerRunning;
    }

public:
    static HRESULT CreateInstance(PhoneCallAudio **audio);
    void Shutdown();
    HRESULT StartSession(ULONG policy, ULONGLONG& generation);
    HRESULT EndSession(ULONGLONG& generation);
    bool IsSessionStarted();
    HRESULT SetRoutingPolicy(ULONG policy);
    HRESULT GetRoutingPolicy(ULONG *policy);
    HRESULT SetCallState(const TelephonyInstanceData& data, ULONG state);
    HRESULT GetCallState(const TelephonyInstanceData& data, ULONG *state, bool sync);
    HRESULT ProviderChange(const TelephonyInstanceData& data, ULONG operation);
    HRESULT SetMute(const TelephonyInstanceData& data, ULONG flow, BOOL mute);
    HRESULT GetMute(const TelephonyInstanceData& data, ULONG flow, BOOL *mute, bool sync);
    HRESULT SetVolume(float volume);
    HRESULT GetMaxCallInstanceCount(ULONG *count);
    HRESULT GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data);

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override;
    STDMETHODIMP OnDeviceStateChanged(LPCWSTR id, DWORD state) override;
    STDMETHODIMP OnDeviceAdded(LPCWSTR id) override;
    STDMETHODIMP OnDeviceRemoved(LPCWSTR id) override;
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR id) override;
    STDMETHODIMP OnPropertyValueChanged(LPCWSTR id, const PROPERTYKEY key) override;
};
