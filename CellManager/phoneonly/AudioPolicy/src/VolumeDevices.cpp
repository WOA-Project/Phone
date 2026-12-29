/*++

Module Name:

    VolumeDevices.cpp

Abstract:

    Enumerates active render endpoints and the default console device as in
    CVolumeManager::CreateEndpointContexts and RuntimeClassInitialize (apm18).
    Keeps the volume subscriptions across successive snapshots.

--*/

#include "VolumeDevices.h"
#include "VolumePolicy.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/implements.h>

namespace PhoneAudio
{
namespace
{
using namespace Microsoft::WRL;

const PROPERTYKEY SavedGroups =
    {{0x39130de6, 0xc60d, 0x476d, {0x98, 0x29, 0xff, 0x9c, 0x05, 0x52, 0x3c, 0x74}}, 2};
const GUID EndpointWrite = {0x68f64c3d, 0x67cc, 0x4e8b, {0xa1, 0x7f, 0x3f, 0xa6, 0x4e, 0xaa, 0x47, 0x61}};

//
// Only detachment takes the exclusive lock. A callback never waits for the worker and a late
// callback on a referenced notification object cannot reach an owner that has gone away.
//
class EventTarget
{
public:
    explicit EventTarget(VolumeDeviceEvents& events) :
        m_events(&events)
    {
    }

    void Detach()
    {
        AcquireSRWLockExclusive(&m_lock);
        m_events = nullptr;
        ReleaseSRWLockExclusive(&m_lock);
    }

    template <typename Notify>
    HRESULT Send(Notify notify)
    {
        if (TryAcquireSRWLockShared(&m_lock))
        {
            if (m_events)
            {
                notify(*m_events);
            }

            ReleaseSRWLockShared(&m_lock);
        }

        return S_OK;
    }

private:
    SRWLOCK m_lock = SRWLOCK_INIT;
    VolumeDeviceEvents *m_events;
};

struct DevicesCallback WrlFinal : RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMNotificationClient>
{
    EventTarget Target;

    explicit DevicesCallback(VolumeDeviceEvents& events) :
        Target(events)
    {
    }

    HRESULT Changed()
    {
        return Target.Send([](VolumeDeviceEvents& events)
        {
            events.DevicesChanged();
        });
    }

    STDMETHODIMP OnDeviceStateChanged(LPCWSTR, DWORD) override
    {
        return Changed();
    }

    STDMETHODIMP OnDeviceAdded(LPCWSTR) override
    {
        return Changed();
    }

    STDMETHODIMP OnDeviceRemoved(LPCWSTR) override
    {
        return Changed();
    }

    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override
    {
        return flow == eRender && role == eConsole ? Changed() : S_OK;
    }

    STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY key) override
    {
        //
        // Persisting the groups must not request another snapshot.
        //
        return key == PKEY_Device_FriendlyName || key == PKEY_Device_ContainerId ? Changed() : S_OK;
    }
};

struct LevelCallback WrlFinal : RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioEndpointVolumeCallback>
{
    EventTarget Target;
    WCHAR Id[56];

    LevelCallback(VolumeDeviceEvents& events, PCWSTR id) :
        Target(events)
    {
        wcscpy_s(Id, id);
    }

    STDMETHODIMP OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override
    {
        if (!data)
        {
            return E_POINTER;
        }

        if (IsEqualGUID(data->guidEventContext, EndpointWrite))
        {
            return S_OK;
        }

        return Target.Send([this, data](VolumeDeviceEvents& events)
        {
            events.VolumeChanged(Id, data->guidEventContext, data->fMasterVolume, data->bMuted != FALSE);
        });
    }
};

struct Subscription
{
    ComPtr<IAudioEndpointVolume> Volume;
    ComPtr<LevelCallback> Callback;

    ~Subscription()
    {
        if (Callback)
        {
            Callback->Target.Detach();
            Volume->UnregisterControlChangeNotify(Callback.Get());
        }
    }

    HRESULT Open(IMMDevice *device, PCWSTR id, VolumeDeviceEvents& events)
    {
        HRESULT hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                      reinterpret_cast<void **>(Volume.GetAddressOf()));
        if (FAILED(hr))
        {
            return hr;
        }

        auto callback = Make<LevelCallback>(events, id);
        if (!callback)
        {
            return E_OUTOFMEMORY;
        }

        hr = Volume->RegisterControlChangeNotify(callback.Get());
        if (SUCCEEDED(hr))
        {
            Callback = callback;
        }

        return hr;
    }

    HRESULT Read(VolumeDevice& value)
    {
        BOOL muted = FALSE;
        HRESULT hr = Volume->GetMasterVolumeLevelScalar(&value.Gain);
        if (SUCCEEDED(hr))
        {
            hr = Volume->GetMute(&muted);
        }

        value.Muted = muted != FALSE;
        return hr;
    }
};

using Subscriptions = std::vector<std::shared_ptr<Subscription>>;

std::shared_ptr<Subscription> Find(const Subscriptions& entries, PCWSTR id)
{
    for (const auto& entry : entries)
    {
        if (id && wcscmp(entry->Callback->Id, id) == 0)
        {
            return entry;
        }
    }

    return {};
}

HRESULT ReadId(IMMDevice *device, std::wstring& result)
{
    PWSTR id = nullptr;
    HRESULT hr = device->GetId(&id);
    std::unique_ptr<WCHAR, decltype(&CoTaskMemFree)> release(id, CoTaskMemFree);
    if (FAILED(hr))
    {
        return hr;
    }

    if (!id || !*id || wcsnlen(id, 56) == 56)
    {
        return E_INVALIDARG;
    }

    result = id;
    return S_OK;
}

struct Property
{
    PROPVARIANT Value = {};

    ~Property()
    {
        PropVariantClear(&Value);
    }
};

HRESULT ReadProperties(IMMDevice *device, VolumeDevice& value)
{
    ComPtr<IPropertyStore> store;
    HRESULT hr = device->OpenPropertyStore(STGM_READ, &store);
    if (FAILED(hr))
    {
        return hr;
    }

    Property name, container, saved;
    hr = store->GetValue(PKEY_Device_FriendlyName, &name.Value);
    if (FAILED(hr))
    {
        return hr;
    }

    if (name.Value.vt == VT_LPWSTR && name.Value.pwszVal)
    {
        value.Name = name.Value.pwszVal;
    }

    if (SUCCEEDED(store->GetValue(PKEY_Device_ContainerId, &container.Value)) &&
        container.Value.vt == VT_CLSID && container.Value.puuid)
    {
        value.ContainerId = *container.Value.puuid;
    }

    hr = store->GetValue(SavedGroups, &saved.Value);
    if (FAILED(hr) && hr != E_NOTFOUND)
    {
        //
        // Preserve the saved value if the store could not read it.
        //
        return hr;
    }

    if (SUCCEEDED(hr) && saved.Value.vt == VT_BLOB)
    {
        const auto& blob = saved.Value.blob;
        if (!blob.cbSize || !blob.pBlobData)
        {
            return E_INVALIDARG;
        }

        value.Saved.assign(blob.pBlobData, blob.pBlobData + blob.cbSize);
    }

    return S_OK;
}
}

struct VolumeDevices::State
{
    VolumeDeviceEvents& Events;
    ComPtr<DevicesCallback> Callback;
    ComPtr<IMMDeviceEnumerator> Enumerator;
    Subscriptions Active;

    State(VolumeDeviceEvents& events, IMMDeviceEnumerator *enumerator) :
        Events(events),
        Enumerator(enumerator)
    {
    }

    //
    // Reuse the subscriptions to active endpoints. Replace the old set only after reading
    // all devices and the console default.
    //
    HRESULT Collect(std::vector<VolumeDevice>& devices, std::wstring& defaultId)
    {
        ComPtr<IMMDeviceCollection> collection;
        UINT count = 0;
        HRESULT hr = Enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection);
        if (FAILED(hr) || FAILED(hr = collection->GetCount(&count)))
        {
            return hr;
        }

        Subscriptions next;
        for (UINT i = 0; i < count; ++i)
        {
            ComPtr<IMMDevice> device;
            VolumeDevice value;
            hr = collection->Item(i, &device);
            if (FAILED(hr) || FAILED(hr = ReadId(device.Get(), value.Id)))
            {
                return hr;
            }

            PCWSTR id = value.Id.c_str();
            if (Find(next, id))
            {
                continue;
            }

            hr = ReadProperties(device.Get(), value);
            if (FAILED(hr))
            {
                return hr;
            }

            auto entry = Find(Active, id);
            if (entry)
            {
                hr = entry->Read(value);
                if (FAILED(hr) && hr != AUDCLNT_E_DEVICE_INVALIDATED && hr != RPC_E_DISCONNECTED)
                {
                    return hr;
                }
            }

            if (!entry || FAILED(hr))
            {
                //
                // An unplug and restart may have invalidated the old interface without changing the ID.
                // Subscribe before reading so a change racing the initial read reaches the queue.
                //
                entry = std::make_shared<Subscription>();
                hr = entry->Open(device.Get(), id, Events);
                if (FAILED(hr) || FAILED(hr = entry->Read(value)))
                {
                    return hr;
                }
            }

            if (!ValidGain(value.Gain))
            {
                return E_INVALIDARG;
            }

            next.push_back(entry);
            devices.push_back(std::move(value));
        }

        ComPtr<IMMDevice> current;
        hr = Enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &current);
        if (SUCCEEDED(hr))
        {
            hr = ReadId(current.Get(), defaultId);
        }

        if (FAILED(hr) && hr != E_NOTFOUND)
        {
            return hr;
        }

        Active.swap(next);
        return S_OK;
    }
};

VolumeDevices::VolumeDevices() = default;

VolumeDevices::~VolumeDevices()
{
    Stop();
}

HRESULT VolumeDevices::Start(VolumeDeviceEvents& events)
{
    if (m_state)
    {
        return E_UNEXPECTED;
    }

    ComPtr<IMMDeviceEnumerator> enumerator;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
    return FAILED(hr) ? hr : Start(events, enumerator.Get());
}

HRESULT VolumeDevices::Start(VolumeDeviceEvents& events, IMMDeviceEnumerator *enumerator)
{
    if (!enumerator)
    {
        return E_POINTER;
    }

    if (m_state)
    {
        return E_UNEXPECTED;
    }

    try
    {
        auto state = std::make_unique<State>(events, enumerator);
        state->Callback = Make<DevicesCallback>(events);
        if (!state->Callback)
        {
            return E_OUTOFMEMORY;
        }

        HRESULT hr = enumerator->RegisterEndpointNotificationCallback(state->Callback.Get());
        if (FAILED(hr))
        {
            return hr;
        }

        m_state = std::move(state);
        return S_OK;
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}

void VolumeDevices::Stop()
{
    if (m_state)
    {
        //
        // The enumerator borrows the callback reference. Keep it alive
        // until unregistration returns.
        //
        m_state->Callback->Target.Detach();
        m_state->Enumerator->UnregisterEndpointNotificationCallback(m_state->Callback.Get());
        m_state.reset();
    }
}

HRESULT VolumeDevices::Snapshot(std::vector<VolumeDevice>& devices, std::wstring& defaultId)
{
    if (!m_state)
    {
        return E_UNEXPECTED;
    }

    try
    {
        std::vector<VolumeDevice> next;
        std::wstring selected;
        HRESULT hr = m_state->Collect(next, selected);
        if (SUCCEEDED(hr))
        {
            devices.swap(next);
            defaultId.swap(selected);
        }

        return hr;
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}

HRESULT VolumeDevices::SetMaster(PCWSTR id, float gain)
{
    if (!m_state)
    {
        return E_UNEXPECTED;
    }

    auto entry = Find(m_state->Active, id);
    if (!entry || !ValidGain(gain))
    {
        return E_INVALIDARG;
    }

    return entry->Volume->SetMasterVolumeLevelScalar(gain, &EndpointWrite);
}

HRESULT VolumeDevices::Persist(PCWSTR id, const BYTE *data, size_t size)
{
    if (!m_state)
    {
        return E_UNEXPECTED;
    }

    if (!data || !size || size > MAXDWORD || !Find(m_state->Active, id))
    {
        return E_INVALIDARG;
    }

    ComPtr<IMMDevice> device;
    ComPtr<IPropertyStore> store;
    HRESULT hr = m_state->Enumerator->GetDevice(id, &device);
    if (FAILED(hr) || FAILED(hr = device->OpenPropertyStore(STGM_WRITE, &store)))
    {
        return hr;
    }

    //
    // SetValue takes a const PROPVARIANT. The caller owns the bytes
    // throughout this synchronous call.
    //
    PROPVARIANT saved = {};
    saved.vt = VT_BLOB;
    saved.blob.cbSize = static_cast<ULONG>(size);
    saved.blob.pBlobData = const_cast<BYTE *>(data);
    hr = store->SetValue(SavedGroups, saved);
    if (hr == INPLACE_S_TRUNCATED)
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    return FAILED(hr) ? hr : store->Commit();
}
}
