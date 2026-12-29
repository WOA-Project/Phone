/*++

Module Name:

    EndpointVolumeContext.cpp

Abstract:

    The volume groups of an endpoint, and what happens when someone else changes the volume of the endpoint.
    onecorepolicymanager\endpointvolumecontext.cpp of Phone 18362.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "Lock.h"
#include "VolumeManager.h"
#include <new>
#include <wrl/client.h>
#include <wrl/implements.h>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

const GUID VolumeChangedByGroups = {0x68f64c3d, 0x67cc, 0x4e8b, {0xa1, 0x7f, 0x3f, 0xa6, 0x4e, 0xaa, 0x47, 0x61}};
const GUID VolumeChangedByEndpoint = {0x070dd46c, 0x896a, 0x496d, {0x9b, 0x64, 0x33, 0x1a, 0xfc, 0x51, 0x5d, 0x14}};

//
// The endpoint may call after the context is gone, so this is an object of its own.
//
class EndpointVolumeContext::Listener : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioEndpointVolumeCallback>
{
    EndpointVolumeContext *m_context;
    CRITICAL_SECTION m_section;

public:
    explicit Listener(EndpointVolumeContext *context) : m_context(context)
    {
        InitializeCriticalSectionEx(&m_section, 0, 0);
    }

    ~Listener()
    {
        DeleteCriticalSection(&m_section);
    }

    void Disconnect()
    {
        const Lock lock(m_section);
        m_context = nullptr;
    }

    IFACEMETHODIMP OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA *data) override
    {
        const Lock lock(m_section);
        if ((m_context != nullptr) && (data != nullptr))
        {
            try
            {
                m_context->OnEndpointVolumeChanged(*data);
            }
            catch (const std::bad_alloc&)
            {
                return E_OUTOFMEMORY;
            }
        }
        return S_OK;
    }
};

EndpointVolumeContext::EndpointVolumeContext(VolumeSystem& system) : m_system(system)
{
    InitializeCriticalSectionEx(&m_section, 0, 0);
}

EndpointVolumeContext::~EndpointVolumeContext()
{
    if (m_listener != nullptr)
    {
        m_listener->Disconnect();
        ComPtr<IUnknown> strip;
        if (SUCCEEDED(m_system.GetVolumeStrip(m_endpoint.c_str(), &strip)))
        {
            CallSlot<HRESULT>(strip.Get(), VolumeStrip::DeleteNotification,
                              static_cast<IAudioEndpointVolumeCallback *>(m_listener));
        }
        m_listener->Release();
    }
    DeleteCriticalSection(&m_section);
}

HRESULT EndpointVolumeContext::Initialize(PCWSTR endpoint)
{
    m_endpoint = endpoint;
    m_listener = Microsoft::WRL::Make<Listener>(this).Detach();
    if (m_listener == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    ComPtr<IUnknown> strip;
    const HRESULT hr = m_system.GetVolumeStrip(endpoint, &strip);
    if (SUCCEEDED(hr))
    {
        CallSlot<HRESULT>(strip.Get(), VolumeStrip::AddNotification, static_cast<IAudioEndpointVolumeCallback *>(m_listener));
    }
    return hr;
}

void EndpointVolumeContext::SetGroups(VolumeGroups groups)
{
    const Lock lock(m_section);
    Groups = std::move(groups);
}

std::shared_ptr<VolumeGroup> EndpointVolumeContext::FindGroup(PCWSTR name) const
{
    const Lock lock(m_section);
    const auto found = Groups.find(name);
    return (found != Groups.end()) ? found->second : nullptr;
}

//
// An endpoint with one group, for example a headset that only plays media, takes the volume over into the group. With more
// than one nobody could say which is meant.
//
HRESULT EndpointVolumeContext::OnEndpointVolumeChanged(const AUDIO_VOLUME_NOTIFICATION_DATA& data)
{
    std::wstring group;
    {
        const Lock lock(m_section);
        if ((Groups.size() != 1) || (data.guidEventContext == VolumeChangedByGroups))
        {
            return S_OK;
        }
        group = Groups.begin()->first;
    }

    ComPtr<IUnknown> strip;
    HRESULT hr = m_system.GetVolumeStrip(m_endpoint.c_str(), &strip);
    if (FAILED(hr))
    {
        return hr;
    }

    float volume = 0;
    hr = CallSlot<HRESULT>(strip.Get(), VolumeStrip::GetLevel, &volume);
    if (FAILED(hr))
    {
        return hr;
    }
    m_system.NotifyVolumeGroupVolumeChange(m_endpoint.c_str(), group.c_str(), VolumeChangedByEndpoint, volume);

    BOOL mute = FALSE;
    hr = CallSlot<HRESULT>(strip.Get(), VolumeStrip::GetMute, &mute);
    if (FAILED(hr))
    {
        return hr;
    }
    return m_system.NotifyVolumeGroupMuteChange(m_endpoint.c_str(), group.c_str(), mute != FALSE);
}
