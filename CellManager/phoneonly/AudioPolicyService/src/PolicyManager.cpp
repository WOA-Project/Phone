/*++

Module Name:

    PolicyManager.cpp

Abstract:

    See PolicyManager.h.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "Lock.h"
#include "PolicyManager.h"
#include <algorithm>
#include <climits>
#include <new>

namespace
{
//
// Compared with the symbols of 26 builds from 18362 to 29728
//
const PolicyManagerLayout Layouts[] = {
    // 18362 to 18912
    {{0x41a1b37a, 0xc1a0, 0x4645, {0xb9, 0x3b, 0x95, 0x27, 0x0d, 0x33, 0x96, 0xe6}}, 5, 0, 40, 20, 6},
    // 19041 to 20150
    {{0x8f8e7c52, 0x82cb, 0x4cbc, {0xb1, 0x75, 0x3f, 0xe6, 0xf0, 0xaf, 0xb4, 0xe1}}, 5, 0, 40, 20, 6},
    // 21277 to 22518
    {{0xb7bf3b49, 0xfafe, 0x4512, {0xab, 0x94, 0xc5, 0x68, 0x16, 0x57, 0xae, 0xd0}}, 6, 15, 40, 20, 5},
    // 22631 and later
    {{0x7cd77114, 0xb031, 0x4a63, {0xbf, 0x09, 0x9f, 0xd4, 0x6c, 0x76, 0x29, 0xd0}}, 6, 15, 39, 19, 5},
};

const GUID SessionInternalEventsId = {0xa68ab569, 0xb923, 0x4330, {0xa2, 0x58, 0x17, 0x35, 0x41, 0x2d, 0x39, 0x2e}};
const GUID SessionPolicyControlId = {0xd8f0a3ea, 0xc16c, 0x4c58, {0x97, 0xbc, 0x5e, 0xc8, 0x4a, 0xe5, 0x97, 0xf4}};

//
// Slots that are the same in all of them
//
constexpr ULONG GetPolicyVolumeSlot = 8;       // IAudioPolicyManager
constexpr ULONG OnStreamStateChangedSlot = 10; // ISessionInternalEvents
constexpr ULONG RecalculateVolumeSlot = 3;     // IAudioSessionPolicyControl, up to 20150

constexpr ULONG LongestTable = 64;
constexpr ULONG VolumeUpdateOfPolicy = 2; // what phones pass after a change of a group
constexpr ULONG AudioSessionExpired = 2;

constexpr ULONG64 VolumeContextStateName = 0x02821B2CA3BC3875; // WNF_AUDC_VOLUME_CONTEXT

std::unique_ptr<std::wstring> CopyText(PCWSTR text)
{
    return (text != nullptr) ? std::make_unique<std::wstring>(text) : nullptr;
}

PCWSTR TextOf(const std::unique_ptr<std::wstring>& text)
{
    return (text != nullptr) ? text->c_str() : nullptr;
}

//
// std::function wants to copy what it holds, a unique_ptr does not
//
template <class Function>
HRESULT AddTo(SerialWorkQueue& queue, Function function)
{
    try
    {
        const auto shared = std::make_shared<Function>(std::move(function));
        return queue.Add([shared] { (*shared)(); });
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}
}

//
// The table may be followed by the end of the section, so this copies no more than there is.
//
HRESULT PolicyManager::Interface::Attach(IUnknown *object)
{
    void **const table = *reinterpret_cast<void ***>(object);
    MEMORY_BASIC_INFORMATION memory;
    if (VirtualQuery(table, &memory, sizeof(memory)) == 0)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    const size_t available = static_cast<BYTE *>(memory.BaseAddress) + memory.RegionSize - reinterpret_cast<BYTE *>(table);
    const size_t count = (std::min)(available / sizeof(void *), static_cast<size_t>(LongestTable));

    Copy = static_cast<void **>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, LongestTable * sizeof(void *)));
    if (Copy == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    memcpy(Copy, table, count * sizeof(void *));
    Object = object;
    Original = table;
    return S_OK;
}

void PolicyManager::Interface::Replace(ULONG slot, void *function)
{
    Copy[slot] = function;
}

void PolicyManager::Interface::Commit()
{
    InterlockedExchangePointer(reinterpret_cast<void **>(Object), Copy);
}

void PolicyManager::Interface::Detach()
{
    InterlockedExchangePointer(reinterpret_cast<void **>(Object), Original);
}

PolicyManager::PolicyManager()
{
    InitializeCriticalSectionEx(&m_cellularCallsSection, 0, 0);
}

PolicyManager& PolicyManager::Instance()
{
    //
    // Never destroyed: the DLL goes when the service stops, after Shutdown
    //
    alignas(PolicyManager) static BYTE storage[sizeof(PolicyManager)];
    static PolicyManager *const instance = new (storage) PolicyManager();
    return *instance;
}

HRESULT PolicyManager::Attach(IUnknown *policyManager, IUnknown *volumeProvider, IUnknown *telephonyControl)
{
    if (m_attached)
    {
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
    }

    const PolicyManagerLayout *layout = nullptr;
    ComPtr<IUnknown> notificationManager;
    for (const PolicyManagerLayout& candidate : Layouts)
    {
        if (SUCCEEDED(policyManager->QueryInterface(candidate.NotificationManager,
                                                    reinterpret_cast<void **>(notificationManager.ReleaseAndGetAddressOf()))))
        {
            layout = &candidate;
            break;
        }
    }
    if (layout == nullptr)
    {
        return E_NOINTERFACE; // a build with yet another layout
    }
    ComPtr<IUnknown> sessionEvents;
    HRESULT hr =
        policyManager->QueryInterface(SessionInternalEventsId, reinterpret_cast<void **>(sessionEvents.GetAddressOf()));
    if (SUCCEEDED(hr))
    {
        hr = m_policyManager.Attach(policyManager);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_notificationManager.Attach(notificationManager.Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = m_sessionEvents.Attach(sessionEvents.Get());
    }
    if (SUCCEEDED(hr))
    {
        hr = m_queue.Open();
    }
    if (FAILED(hr))
    {
        return hr;
    }

    m_layout = layout;
    m_volumeProvider = volumeProvider;
    m_telephonyControl = telephonyControl;

    m_policyManager.Replace(GetPolicyVolumeSlot, reinterpret_cast<void *>(GetPolicyVolumeForStreamClass));
    m_policyManager.Replace(layout->OnCellularCallStateChanged, reinterpret_cast<void *>(OnCellularCallStateChanged));
    m_policyManager.Replace(layout->Shutdown, reinterpret_cast<void *>(Shutdown));
    m_notificationManager.Replace(layout->NotifyVolumeGroupVolumeChange, reinterpret_cast<void *>(NotifyVolumeGroupVolume));
    m_notificationManager.Replace(layout->NotifyVolumeGroupVolumeChange + 1, reinterpret_cast<void *>(NotifyVolumeGroupMute));
    m_notificationManager.Replace(layout->NotifyVolumeGroupVolumeChange + 2,
                                  reinterpret_cast<void *>(NotifyBalanceGroupBalance));
    m_sessionEvents.Replace(OnStreamStateChangedSlot, reinterpret_cast<void *>(OnStreamStateChanged));

    //
    // First in the queue. The service is still starting, which the device enumerator does not need to wait for here.
    //
    hr = AddTo(m_queue, [this] { Start(); });
    if (FAILED(hr))
    {
        m_queue.Close();
        return hr;
    }
    m_attached = true;
    m_sessionEvents.Commit();
    m_notificationManager.Commit();
    m_policyManager.Commit();
    return S_OK;
}

//
// If this fails, nothing ever sets m_volumes and Windows goes on without volume groups.
//
void PolicyManager::Start()
{
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_enumerator))))
    {
        return;
    }
    auto volumes = std::make_unique<VolumeManager>(static_cast<VolumeSystem&>(*this));
    if (FAILED(volumes->Initialize()))
    {
        return;
    }
    m_volumes = std::move(volumes);
    {
        const ExclusiveLock lock(m_startedLock);
        m_started = true;
    }
    m_enumerator->RegisterEndpointNotificationCallback(this);
    m_volumes->CreateEndpointContexts();
    RefreshPolicyVolumes();
}

ULONG_PTR STDMETHODCALLTYPE PolicyManager::Shutdown(IUnknown *self)
{
    PolicyManager& manager = Instance();
    manager.m_policyManager.Detach();
    manager.m_notificationManager.Detach();
    manager.m_sessionEvents.Detach();

    manager.m_queue.Close();
    {
        const ExclusiveLock lock(manager.m_startedLock);
        manager.m_started = false;
    }
    if (manager.m_volumes != nullptr)
    {
        manager.m_enumerator->UnregisterEndpointNotificationCallback(&manager);
    }
    manager.m_volumes.reset();
    manager.m_playingSessions.clear();
    {
        const Lock lock(manager.m_cellularCallsSection);
        manager.m_cellularCalls.clear();
    }
    manager.m_enumerator.Reset();
    manager.m_telephonyControl.Reset();
    manager.m_volumeProvider.Reset();
    manager.m_attached = false;
    return CallSlot<ULONG_PTR>(self, manager.m_layout->Shutdown);
}

//
// Has the audio service ask for the volumes of all streams again
//
void PolicyManager::RefreshPolicyVolumes()
{
    if (m_layout->RefreshPolicyVolumes != 0)
    {
        CallSlot<HRESULT>(m_notificationManager.Object, m_layout->RefreshPolicyVolumes, VolumeUpdateOfPolicy);
        return;
    }
    for (const auto& entry : m_playingSessions)
    {
        IUnknown *const session = entry.first.Get();
        ComPtr<IUnknown> control;
        if ((CallSlot<ULONG>(session, AudioSession::GetState) != AudioSessionExpired) &&
            SUCCEEDED(session->QueryInterface(SessionPolicyControlId, reinterpret_cast<void **>(control.GetAddressOf()))))
        {
            CallSlot<HRESULT>(control.Get(), RecalculateVolumeSlot, VolumeUpdateOfPolicy, static_cast<void *>(nullptr),
                              ULONG_MAX, 0ul, 0ul);
        }
    }
}

HRESULT STDMETHODCALLTYPE PolicyManager::GetPolicyVolumeForStreamClass(IUnknown *self, IUnknown *client,
                                                                       StreamCategoryPolicyVolumes *volumes)
{
    PolicyManager& manager = Instance();
    const auto original = reinterpret_cast<decltype(&GetPolicyVolumeForStreamClass)>(
        manager.m_policyManager.Original[GetPolicyVolumeSlot]);
    const HRESULT hr = original(self, client, volumes);
    if (SUCCEEDED(hr))
    {
        const SharedLock lock(manager.m_startedLock);
        if (manager.m_started)
        {
            try
            {
                volumes->VolumeGroupShare = manager.m_volumes->GetVolumeGroupShare(client);
            }
            catch (const std::bad_alloc&)
            {
                // The share stays 1
            }
        }
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE PolicyManager::OnCellularCallStateChanged(IUnknown *self, IUnknown *process, ULONG flow,
                                                                    PCWSTR endpoint, ULONG state)
{
    PolicyManager& manager = Instance();
    if (endpoint != nullptr)
    {
        try
        {
            const Lock lock(manager.m_cellularCallsSection);
            if (state == AudioStreamActive)
            {
                manager.m_cellularCalls[endpoint]++;
            }
            else
            {
                const auto call = manager.m_cellularCalls.find(endpoint);
                if ((call != manager.m_cellularCalls.end()) && (--call->second <= 0))
                {
                    manager.m_cellularCalls.erase(call);
                }
            }
        }
        catch (const std::bad_alloc&)
        {
            // The volume of the call stays as it is
        }
    }
    const auto original = reinterpret_cast<decltype(&OnCellularCallStateChanged)>(
        manager.m_policyManager.Original[manager.m_layout->OnCellularCallStateChanged]);
    return original(self, process, flow, endpoint, state);
}

HRESULT PolicyManager::VolumeGroupVolumeChanged(PCWSTR endpoint, PCWSTR group, const GUID& context, float volume)
{
    if (group == nullptr)
    {
        return E_INVALIDARG;
    }
    {
        const SharedLock lock(m_startedLock);
        if (m_started)
        {
            m_volumes->UpdateLastRequestedVolumeGroupVolume(endpoint, group, volume);
        }
    }
    return AddTo(m_queue, [this, endpointCopy = CopyText(endpoint), groupCopy = std::wstring(group), context] {
        bool changed = false;
        if (m_volumes != nullptr)
        {
            m_volumes->VolumeGroupVolumeChanged(TextOf(endpointCopy), groupCopy.c_str(), changed, context);
        }
        if (changed)
        {
            RefreshPolicyVolumes();
        }
    });
}

HRESULT PolicyManager::VolumeGroupMuteChanged(PCWSTR endpoint, PCWSTR group, bool mute)
{
    if (group == nullptr)
    {
        return E_INVALIDARG;
    }
    return AddTo(m_queue, [this, endpointCopy = CopyText(endpoint), groupCopy = std::wstring(group), mute] {
        bool changed = false;
        if (m_volumes != nullptr)
        {
            m_volumes->VolumeGroupMuteChanged(TextOf(endpointCopy), groupCopy.c_str(), mute, changed);
        }
        if (changed)
        {
            RefreshPolicyVolumes();
        }
    });
}

//
// Desktop has these three too, without anything in them.
//
HRESULT STDMETHODCALLTYPE PolicyManager::NotifyVolumeGroupVolume(IUnknown *, PCWSTR endpoint, PCWSTR group,
                                                                 const GUID *context, float volume)
{
    try
    {
        return Instance().VolumeGroupVolumeChanged(endpoint, group, (context != nullptr) ? *context : GUID_NULL, volume);
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}

HRESULT STDMETHODCALLTYPE PolicyManager::NotifyVolumeGroupMute(IUnknown *, PCWSTR endpoint, PCWSTR group, bool mute)
{
    try
    {
        return Instance().VolumeGroupMuteChanged(endpoint, group, mute);
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}

HRESULT STDMETHODCALLTYPE PolicyManager::NotifyBalanceGroupBalance(IUnknown *, PCWSTR group, float balance)
{
    if (group == nullptr)
    {
        return E_INVALIDARG;
    }
    PolicyManager& manager = Instance();
    try
    {
        return AddTo(manager.m_queue, [&manager, groupCopy = std::wstring(group), balance] {
            if (manager.m_volumes != nullptr)
            {
                manager.m_volumes->UpdateBalanceForBalanceGroup(groupCopy.c_str(), balance);
            }
        });
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
}

HRESULT STDMETHODCALLTYPE PolicyManager::OnStreamStateChanged(IUnknown *self, IUnknown *session, ULONG oldState,
                                                              ULONG newState, IUnknown *stream)
{
    PolicyManager& manager = Instance();
    if ((session != nullptr) && (stream != nullptr))
    {
        AddTo(manager.m_queue, [&manager, sessionReference = ComPtr<IUnknown>(session),
                                streamReference = ComPtr<IUnknown>(stream), newState] {
            manager.HandleStreamStateChanged(sessionReference.Get(), streamReference.Get(),
                                             static_cast<AudioStreamState>(newState));
        });
    }
    const auto original = reinterpret_cast<decltype(&OnStreamStateChanged)>(
        manager.m_sessionEvents.Original[OnStreamStateChangedSlot]);
    return original(self, session, oldState, newState, stream);
}

void PolicyManager::HandleStreamStateChanged(IUnknown *session, IUnknown *stream, AudioStreamState state)
{
    if (m_volumes == nullptr)
    {
        return;
    }
    if (m_layout->RefreshPolicyVolumes == 0)
    {
        const auto playing = m_playingSessions.find(session);
        if (state == AudioStreamActive)
        {
            m_playingSessions[session]++;
        }
        else if ((playing != m_playingSessions.end()) && (--playing->second == 0))
        {
            m_playingSessions.erase(playing);
        }
    }

    ComPtr<IUnknown> process;
    if (FAILED(CallSlot<HRESULT>(stream, AudioStream::GetProcess, process.GetAddressOf())))
    {
        return;
    }
    const EDataFlow flow = CallSlot<BOOL>(stream, AudioStream::IsCaptureStream) ? eCapture : eRender;
    m_volumes->HandleStreamStateChanged(process.Get(), CallSlot<PCWSTR>(session, AudioSession::GetEndpointId),
                                        CallSlot<ULONG>(stream, AudioStream::GetCategory), flow, state);
}

HKEY PolicyManager::MachineKey()
{
    return HKEY_LOCAL_MACHINE;
}

IMMDeviceEnumerator *PolicyManager::Enumerator()
{
    return m_enumerator.Get();
}

HRESULT PolicyManager::GetVolumeStrip(PCWSTR endpoint, IUnknown **strip)
{
    return CallSlot<HRESULT>(m_volumeProvider.Get(), m_layout->GetVolumeStrip, endpoint, strip);
}

bool PolicyManager::IsCellularCallActive(PCWSTR endpoint)
{
    const Lock lock(m_cellularCallsSection);
    return m_cellularCalls.find(endpoint) != m_cellularCalls.end();
}

HRESULT PolicyManager::SetCellularVolume(float volume)
{
    return (m_telephonyControl != nullptr)
               ? CallSlot<HRESULT>(m_telephonyControl.Get(), TelephonyControl::SetVolume, volume)
               : S_OK;
}

void PolicyManager::PublishVolumeContext(const void *data, ULONG size)
{
    using RtlPublishWnfStateData = LONG(NTAPI *)(ULONG64 name, const GUID *type, const void *data, ULONG size, const void *scope);
    static const auto publish = reinterpret_cast<RtlPublishWnfStateData>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlPublishWnfStateData"));
    if (publish != nullptr)
    {
        publish(VolumeContextStateName, nullptr, data, size, nullptr);
    }
}

HRESULT PolicyManager::NotifyVolumeGroupVolumeChange(PCWSTR endpoint, PCWSTR group, const GUID& context, float volume)
{
    return VolumeGroupVolumeChanged(endpoint, group, context, volume);
}

HRESULT PolicyManager::NotifyVolumeGroupMuteChange(PCWSTR endpoint, PCWSTR group, bool mute)
{
    return VolumeGroupMuteChanged(endpoint, group, mute);
}

HRESULT PolicyManager::BeginGracePeriod(PCWSTR endpoint, PCWSTR group, DWORD milliseconds,
                                        std::unique_ptr<SerialWorkQueue::Timer>& timer)
{
    return m_queue.AddLater(
        milliseconds,
        [volumes = m_volumes.get(), endpointCopy = std::wstring(endpoint), groupCopy = std::wstring(group)] {
            volumes->GracePeriodExpired(endpointCopy.c_str(), groupCopy.c_str());
        },
        timer);
}

IFACEMETHODIMP PolicyManager::QueryInterface(REFIID id, void **object)
{
    if ((id != __uuidof(IUnknown)) && (id != __uuidof(IMMNotificationClient)))
    {
        *object = nullptr;
        return E_NOINTERFACE;
    }
    *object = static_cast<IMMNotificationClient *>(this);
    return S_OK;
}

IFACEMETHODIMP_(ULONG) PolicyManager::AddRef()
{
    return 2;
}

IFACEMETHODIMP_(ULONG) PolicyManager::Release()
{
    return 1;
}

IFACEMETHODIMP PolicyManager::OnDeviceStateChanged(PCWSTR endpoint, DWORD state)
{
    return AddTo(m_queue, [this, endpointCopy = std::wstring(endpoint), state] {
        ComPtr<IMMDevice> device;
        ComPtr<IMMEndpoint> properties;
        EDataFlow flow;
        if (SUCCEEDED(m_enumerator->GetDevice(endpointCopy.c_str(), &device)) && SUCCEEDED(device.As(&properties)) &&
            SUCCEEDED(properties->GetDataFlow(&flow)) && (flow == eRender))
        {
            m_volumes->HandleRenderEndpointStateChanged(endpointCopy.c_str(), state == DEVICE_STATE_ACTIVE);
        }
    });
}

IFACEMETHODIMP PolicyManager::OnDeviceAdded(PCWSTR)
{
    return S_OK;
}

IFACEMETHODIMP PolicyManager::OnDeviceRemoved(PCWSTR)
{
    return S_OK;
}

IFACEMETHODIMP PolicyManager::OnDefaultDeviceChanged(EDataFlow flow, ERole role, PCWSTR endpoint)
{
    if ((flow != eRender) || (role != eConsole))
    {
        return S_OK;
    }
    return AddTo(m_queue, [this, endpointCopy = CopyText(endpoint)] {
        m_volumes->HandleDefaultRenderDeviceChanged(TextOf(endpointCopy));
    });
}

IFACEMETHODIMP PolicyManager::OnPropertyValueChanged(PCWSTR, const PROPERTYKEY)
{
    return S_OK;
}
