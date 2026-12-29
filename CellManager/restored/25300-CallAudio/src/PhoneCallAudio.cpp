/*++

Module Name:

    PhoneCallAudio.cpp

Abstract:

    The phone call of the audio service. Recovered from PhoneCallAudio of audiosrv.dll 23595.

    While a call lasts, and three seconds longer, the sound of Windows follows the call, and the
    call follows the default device for communications.

    Two things are missing, both inside the audio service: it marked the process of the call, and
    it kept the audio hardware free for it.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCallAudio.h"

namespace
{
const ULONG EndTimeout = 3000; // milliseconds

HRESULT RoleFromPolicy(ULONG policy, ULONG *role)
{
    switch (policy)
    {
    case TelephonyRoutingEarpiece:
        *role = RoleEarpiece;
        return S_OK;
    case TelephonyRoutingSpeaker:
        *role = RoleSpeaker;
        return S_OK;
    case TelephonyRoutingBluetooth:
        *role = RoleBluetooth;
        return S_OK;
    case TelephonyRoutingAutomatic:
        *role = eCommunications;
        return S_OK;
    }
    return E_INVALIDARG;
}
}

PhoneCallAudio::PhoneCallAudio()
{
    InitializeCriticalSection(&m_lock);
}

PhoneCallAudio::~PhoneCallAudio()
{
    Shutdown();
    ForgetTelephonyDevices();
    DeleteCriticalSection(&m_lock);
}

HRESULT PhoneCallAudio::CreateInstance(PhoneCallAudio **audio)
{
    *audio = nullptr;
    ComPtr<PhoneCallAudio> object;
    object.Attach(new (std::nothrow) PhoneCallAudio);
    if (object == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    object->m_queue.Attach(new (std::nothrow) WorkQueue);
    if (object->m_queue == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&object->m_enumerator));
    if (SUCCEEDED(hr))
    {
        hr = object->m_enumerator->RegisterEndpointNotificationCallback(object.Get());
    }
    if (FAILED(hr))
    {
        return hr;
    }
    object->m_registered = true;

    object->m_endTimer = CreateThreadpoolTimer(OnPhoneCallEndTimeout, object.Get(), nullptr);
    if (object->m_endTimer == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    object->m_routing.Initialize();

    object->InitPhoneTopology(); // without a telephony driver now, it can still come later
    *audio = object.Detach();
    return S_OK;
}

//
// Not from within a callback, it waits for them.
//
void PhoneCallAudio::Shutdown()
{
    if (m_registered)
    {
        m_registered = false;
        m_enumerator->UnregisterEndpointNotificationCallback(this);
    }

    //
    // A queued device removal may still need the timer. Detach it under
    // the same lock, then let an outstanding callback acquire the lock.
    //
    PTP_TIMER timer;
    {
        Lock lock(m_lock);
        timer = m_endTimer;
        m_endTimer = nullptr;
        m_endTimerRunning = false;
        m_sessions = 0;
        m_role = eCommunications;
        m_routing.RemoveAll();
    }

    if (timer != nullptr)
    {
        SetThreadpoolTimer(timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(timer, TRUE);
        CloseThreadpoolTimer(timer);
    }
}

STDMETHODIMP PhoneCallAudio::QueryInterface(REFIID iid, void **object)
{
    if ((object != nullptr) && (iid == __uuidof(IMMNotificationClient)))
    {
        *object = static_cast<IMMNotificationClient *>(this);
        AddRef();
        return S_OK;
    }
    return Object<IMMNotificationClient>::QueryInterface(iid, object);
}

void PhoneCallAudio::InitPhoneTopology()
{
    Lock lock(m_lock);
    if ((m_topology == nullptr) && SUCCEEDED(PhoneTopology::CreateInstance(m_enumerator.Get(), &m_topology)))
    {
        m_topology->SetCellularRxVolume(m_volume);
        FindTelephonyDevices();
    }
}

//
// The caller holds the lock. Removal ends the session immediately, even
// during the three seconds for which EndSession keeps its routes.
//
void PhoneCallAudio::ReleasePhoneTopology()
{
    m_topology.Reset();
    ForgetTelephonyDevices();
    m_routing.RemoveAll();
    m_sessions = 0;

    //
    // Each control owns at most one session. A control that outlives the
    // driver must not end a session started after the driver returns.
    // Zero denotes a control that has not started a session.
    //
    if (++m_sessionGeneration == 0)
    {
        m_sessionGeneration = 1;
    }

    if (m_endTimerRunning)
    {
        m_endTimerRunning = false;
        SetThreadpoolTimer(m_endTimer, nullptr, 0, 0);
    }
}

void PhoneCallAudio::ForgetTelephonyDevices()
{
    while (m_devices != nullptr)
    {
        TelephonyDevice *device = m_devices;
        m_devices = device->Next;
        CoTaskMemFree(device);
    }
}

//
// Remembers the endpoints whose loss ends cellular audio. Once they are gone, their type can
// no longer be read.
//
void PhoneCallAudio::FindTelephonyDevices()
{
    static const GUID types[] = {
        {0x999f3787, 0x7f77, 0x4a90, {0xaa, 0x01, 0x00, 0xe7, 0x02, 0x27, 0x01, 0x0c}},
        {0x686d7cc0, 0xd903, 0x4258, {0xb4, 0x43, 0x3a, 0x3d, 0x35, 0x80, 0x74, 0x1c}}, // KSNODETYPE_TELEPHONY_BIDI
        {0xd4819615, 0x8194, 0x46fe, {0x88, 0xd0, 0x4e, 0x8b, 0x8b, 0xcb, 0x9a, 0xe4}},
    };

    ComPtr<IMMDeviceCollection> devices;
    UINT count = 0;
    if (FAILED(m_enumerator->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &devices)) ||
        FAILED(devices->GetCount(&count)))
    {
        return;
    }
    for (UINT i = 0; i < count; i++)
    {
        ComPtr<IMMDevice> device;
        ComPtr<IPart> part;
        GUID type;
        LPWSTR id;
        if (FAILED(devices->Item(i, &device)) || FAILED(GetConnectedPart(device.Get(), &part)) ||
            FAILED(part->GetSubType(&type)) || ((type != types[0]) && (type != types[1]) && (type != types[2])) ||
            FAILED(device->GetId(&id)))
        {
            continue;
        }

        const TelephonyDevice *known = m_devices;
        while ((known != nullptr) && (_wcsicmp(known->Id, id) != 0))
        {
            known = known->Next;
        }
        if (known == nullptr)
        {
            const SIZE_T size = (wcslen(id) + 1) * sizeof(WCHAR);
            auto entry = static_cast<TelephonyDevice *>(CoTaskMemAlloc(FIELD_OFFSET(TelephonyDevice, Id) + size));
            if (entry != nullptr)
            {
                CopyMemory(entry->Id, id, size);
                entry->Next = m_devices;
                m_devices = entry;
            }
        }
        CoTaskMemFree(id);
    }
}

//
// The call goes where Windows sends the sound of communications. Only a device that Windows
// may not take as the default one is asked for directly.
//
void PhoneCallAudio::SwitchActivePhoneCallEndpoint(EDataFlow flow)
{
    Lock lock(m_lock);
    if ((m_sessions == 0) || (m_topology == nullptr))
    {
        return;
    }

    ComPtr<IMMDevice> device;
    if ((m_role == eCommunications) || FAILED(FindEndpointForRole(m_enumerator.Get(), flow, m_role, &device)) ||
        DynamicRouting::CanBeDefault(device.Get(), flow))
    {
        device.Reset();
        m_enumerator->GetDefaultAudioEndpoint(flow, eCommunications, &device);
    }
    if (device != nullptr)
    {
        m_topology->SetActiveEndpoint(flow, device.Get());
    }
}

//
// The caller has the lock.
//
HRESULT PhoneCallAudio::DoSetPhoneCallAudioActiveEndpoint(ULONG policy)
{
    ULONG role;
    const HRESULT hr = RoleFromPolicy(policy, &role);
    if (SUCCEEDED(hr))
    {
        m_role = role;
        m_routing.SetCommunicationsRole(m_enumerator.Get(), role);
    }
    return hr;
}

//
// Windows ranked the devices for each role again whenever one came or went.
//
void PhoneCallAudio::OnDevicesChanged(LPCWSTR removedId)
{
    Lock lock(m_lock);

    //
    // Look up the removed endpoint on the work queue. All earlier changes
    // to the topology and its list of endpoint IDs have completed here.
    //
    if (removedId != nullptr)
    {
        for (const TelephonyDevice *device = m_devices; device != nullptr; device = device->Next)
        {
            if (_wcsicmp(device->Id, removedId) == 0)
            {
                ReleasePhoneTopology();
                return;
            }
        }
    }

    if (IsCallActive() && (m_role != eCommunications))
    {
        m_routing.SetCommunicationsRole(m_enumerator.Get(), m_role);
    }
}

HRESULT PhoneCallAudio::StartSession(ULONG policy, ULONGLONG& generation)
{
    Lock lock(m_lock);
    if (generation != m_sessionGeneration)
    {
        m_sessions++;
    }

    const HRESULT hr = DoSetPhoneCallAudioActiveEndpoint(policy);
    if (FAILED(hr))
    {
        generation = 0;
        m_sessions--;
        if (!IsCallActive())
        {
            m_routing.RemoveAll();
        }
        return hr;
    }

    generation = m_sessionGeneration;
    m_endTimerRunning = false;
    SetThreadpoolTimer(m_endTimer, nullptr, 0, 0);
    m_routing.AddConsoleRule();
    SwitchActivePhoneCallEndpoint(eRender);
    SwitchActivePhoneCallEndpoint(eCapture);
    return S_OK;
}

HRESULT PhoneCallAudio::EndSession(ULONGLONG& generation)
{
    Lock lock(m_lock);
    const bool current = generation == m_sessionGeneration;
    generation = 0;

    if (!current || m_sessions == 0)
    {
        return S_OK;
    }

    m_sessions--;
    if (!IsCallActive())
    {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(EndTimeout) * 10000;
        FILETIME time = {due.LowPart, static_cast<DWORD>(due.HighPart)};
        m_endTimerRunning = true;
        SetThreadpoolTimer(m_endTimer, &time, 0, 0);
    }
    return S_OK;
}

void CALLBACK PhoneCallAudio::OnPhoneCallEndTimeout(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    const auto audio = static_cast<PhoneCallAudio *>(context);
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        Lock lock(audio->m_lock);
        if (audio->m_endTimerRunning)
        {
            audio->m_endTimerRunning = false;
            audio->m_role = eCommunications;
            audio->m_routing.RemoveAll();
        }
    }
    if (SUCCEEDED(initialized))
    {
        CoUninitialize();
    }
}

bool PhoneCallAudio::IsSessionStarted()
{
    Lock lock(m_lock);
    return m_sessions != 0;
}

HRESULT PhoneCallAudio::SetRoutingPolicy(ULONG policy)
{
    Lock lock(m_lock);
    if (!IsCallActive())
    {
        return E_UNEXPECTED;
    }
    const HRESULT hr = DoSetPhoneCallAudioActiveEndpoint(policy);
    if (SUCCEEDED(hr))
    {
        SwitchActivePhoneCallEndpoint(eRender);
        SwitchActivePhoneCallEndpoint(eCapture);
    }
    return hr;
}

HRESULT PhoneCallAudio::GetRoutingPolicy(ULONG *policy)
{
    Lock lock(m_lock);
    if (!IsCallActive())
    {
        return E_UNEXPECTED;
    }
    for (ULONG candidate : {TelephonyRoutingEarpiece, TelephonyRoutingSpeaker, TelephonyRoutingBluetooth,
                            TelephonyRoutingAutomatic})
    {
        ULONG role;
        if (SUCCEEDED(RoleFromPolicy(candidate, &role)) && (role == m_role))
        {
            *policy = candidate;
        }
    }
    return S_OK;
}

HRESULT PhoneCallAudio::SetCallState(const TelephonyInstanceData& data, ULONG state)
{
    Lock lock(m_lock);
    if (state > TelephonyStateDisabled)
    {
        return E_INVALIDARG;
    }
    if (!IsCallActive())
    {
        return E_UNEXPECTED;
    }
    if (m_topology == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    return m_topology->IsValidTelephonyInstance(data)
               ? m_topology->SetCellularEnable(data, state == TelephonyStateEnabled)
               : E_INVALIDARG;
}

HRESULT PhoneCallAudio::GetCallState(const TelephonyInstanceData& data, ULONG *state, bool sync)
{
    Lock lock(m_lock);
    if (!sync && !IsCallActive())
    {
        return E_UNEXPECTED;
    }
    *state = TelephonyStateDisabled;
    if (m_topology == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    BOOL enabled = FALSE;
    const HRESULT hr = sync ? m_topology->GetCellularEnableSync(data, &enabled)
                            : m_topology->GetCellularEnable(data, &enabled);
    if (SUCCEEDED(hr))
    {
        *state = enabled ? TelephonyStateEnabled : TelephonyStateDisabled;
    }
    return hr;
}

HRESULT PhoneCallAudio::ProviderChange(const TelephonyInstanceData& data, ULONG operation)
{
    Lock lock(m_lock);
    if (operation > TELEPHONY_PROVIDERCHANGEOP_CANCEL)
    {
        return E_INVALIDARG;
    }
    if (m_topology == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    return m_topology->IsValidTelephonyInstance(data) ? m_topology->SetCellularProviderChange(data, operation)
                                                      : E_INVALIDARG;
}

HRESULT PhoneCallAudio::SetMute(const TelephonyInstanceData& data, ULONG flow, BOOL mute)
{
    Lock lock(m_lock);
    if (flow > TelephonyDataFlowBoth)
    {
        return E_INVALIDARG;
    }
    if (m_topology == nullptr)
    {
        return S_OK;
    }
    HRESULT hr = S_OK;
    if (flow != TelephonyDataFlowTx)
    {
        hr = m_topology->SetCellularRxMute(data, mute);
    }
    if (SUCCEEDED(hr) && (flow != TelephonyDataFlowRx))
    {
        hr = m_topology->SetCellularTxMute(data, mute);
    }
    return hr;
}

HRESULT PhoneCallAudio::GetMute(const TelephonyInstanceData& data, ULONG flow, BOOL *mute, bool sync)
{
    Lock lock(m_lock);
    if (m_topology == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    if (flow > TelephonyDataFlowTx)
    {
        return E_INVALIDARG;
    }
    if (sync)
    {
        return m_topology->GetMuteSync(data, flow, mute);
    }
    return (flow == TelephonyDataFlowRx) ? m_topology->GetCellularRxMute(data, mute)
                                         : m_topology->GetCellularTxMute(data, mute);
}

HRESULT PhoneCallAudio::SetVolume(float volume)
{
    Lock lock(m_lock);
    m_volume = volume;
    return (m_topology != nullptr) ? m_topology->SetCellularRxVolume(volume) : S_OK;
}

HRESULT PhoneCallAudio::GetMaxCallInstanceCount(ULONG *count)
{
    Lock lock(m_lock);
    return (m_topology != nullptr) ? m_topology->GetMaxCallInstanceCount(count)
                                   : HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
}

HRESULT PhoneCallAudio::GetValidTelephonyInstance(ULONG index, TelephonyInstanceData *data)
{
    Lock lock(m_lock);
    return (m_topology != nullptr) ? m_topology->GetValidTelephonyInstance(index, data)
                                   : HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
}

//
// Windows waits for these functions, so the work is done later.
//
STDMETHODIMP PhoneCallAudio::OnDeviceStateChanged(LPCWSTR id, DWORD state)
{
    const ComPtr<PhoneCallAudio> self(this);
    if ((state == DEVICE_STATE_ACTIVE) || (state == DEVICE_STATE_UNPLUGGED))
    {
        return m_queue->AddFunction(
            [self]
            {
                self->InitPhoneTopology();
                self->OnDevicesChanged();
            });
    }

    if (id == nullptr)
    {
        return E_POINTER;
    }

    const size_t count = wcslen(id) + 1;
    std::unique_ptr<WCHAR[]> copy(new (std::nothrow) WCHAR[count]);
    if (!copy)
    {
        return E_OUTOFMEMORY;
    }
    CopyMemory(copy.get(), id, count * sizeof(WCHAR));

    return m_queue->AddFunction(
        [self, removedId = std::move(copy)]
        {
            self->OnDevicesChanged(removedId.get());
        });
}

STDMETHODIMP PhoneCallAudio::OnDeviceAdded(LPCWSTR)
{
    return S_OK;
}

STDMETHODIMP PhoneCallAudio::OnDeviceRemoved(LPCWSTR id)
{
    return OnDeviceStateChanged(id, DEVICE_STATE_NOTPRESENT);
}

STDMETHODIMP PhoneCallAudio::OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR)
{
    if (role != eCommunications)
    {
        return S_OK;
    }
    const ComPtr<PhoneCallAudio> self(this);
    return m_queue->AddFunction([self, flow] { self->SwitchActivePhoneCallEndpoint(flow); });
}

STDMETHODIMP PhoneCallAudio::OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY)
{
    return S_OK;
}
