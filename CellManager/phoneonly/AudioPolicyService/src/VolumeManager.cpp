/*++

Module Name:

    VolumeManager.cpp

Abstract:

    Keeps the volume groups of all endpoints and applies them. onecorepolicymanager\volumemanager.cpp of Phone 18362.

    One thing differs from the phone, see UpdateVolumeForVolumeGroup.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "Lock.h"
#include "VolumeManager.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
constexpr DWORD GracePeriodMilliseconds = 5000; // a group still counts as active that long, for the pause between two songs

//
// ActivateBalanceGroup and UpdateBalanceForBalanceGroup do not say who changed the volume
//
const GUID NoContext = {};

float ShareOf(float volume, float endpointVolume)
{
    return (endpointVolume != 0.0f) ? (std::min)(volume / endpointVolume, 1.0f) : 0.0f;
}
}

VolumeGroup::VolumeGroup()
{
    InitializeCriticalSectionEx(&Section, 0, 0);
}

VolumeGroup::VolumeGroup(const VolumeGroup& other)
    : Name(other.Name), FriendlyName(other.FriendlyName), Streams(other.Streams), Volume(other.Volume), Share(other.Share), Mute(other.Mute),
      Steps(other.Steps), GlyphMuted(other.GlyphMuted), GlyphUnmuted(other.GlyphUnmuted),
      GlyphMutedVibrateOff(other.GlyphMutedVibrateOff), GlyphMutedVibrateOn(other.GlyphMutedVibrateOn),
      DefaultDisplay(other.DefaultDisplay), DisplayOnlyWhenActive(other.DisplayOnlyWhenActive),
      ExclusiveDisplayWhenActive(other.ExclusiveDisplayWhenActive),
      IsLinkedToSystemRingerToggle(other.IsLinkedToSystemRingerToggle),
      IsDefaultMediaVolumeGroup(other.IsDefaultMediaVolumeGroup), ControlsCellularVolume(other.ControlsCellularVolume),
      DefaultVolumeStep(other.DefaultVolumeStep), Balance(other.Balance), Priority(other.Priority),
      UniquePerEndpoint(other.UniquePerEndpoint)
{
    InitializeCriticalSectionEx(&Section, 0, 0);
}

VolumeGroup::~VolumeGroup()
{
    GracePeriod.reset();
    DeleteCriticalSection(&Section);
}

void VolumeGroup::SetLastRequestedVolume(float volume)
{
    const Lock lock(Section);
    LastRequestedVolume = volume;
}

VolumeManager::VolumeManager(VolumeSystem& system) : m_system(system)
{
}

VolumeManager::~VolumeManager()
{
    //
    // One of them may be running, so while everything is still there
    //
    for (const auto& endpoint : m_endpoints)
    {
        for (const auto& group : endpoint.second->Groups)
        {
            group.second->GracePeriod.reset();
        }
    }
}

//
// The rest, CreateEndpointContexts, may take a while and calls the audio service, so the caller does it later.
//
HRESULT VolumeManager::Initialize()
{
    ComPtr<IMMDevice> device;
    if (SUCCEEDED(m_system.Enumerator()->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
    {
        PWSTR id = nullptr;
        if (SUCCEEDED(device->GetId(&id)))
        {
            m_defaultEndpoint = id;
            m_hasDefaultEndpoint = true;
            CoTaskMemFree(id);
        }
    }

    const HRESULT hr = InitializePolicyTable();
    if (SUCCEEDED(hr))
    {
        LoadGlobalVolumeGroupSettings();
    }
    return hr;
}

EndpointVolumeContext *VolumeManager::FindEndpoint(PCWSTR endpoint)
{
    if (endpoint == nullptr)
    {
        return nullptr;
    }
    const auto found = m_endpoints.find(endpoint);
    return (found != m_endpoints.end()) ? found->second.get() : nullptr;
}

HRESULT VolumeManager::CreateEndpointContexts()
{
    ComPtr<IMMDeviceCollection> devices;
    HRESULT hr = m_system.Enumerator()->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices);
    UINT count = 0;
    if (SUCCEEDED(hr))
    {
        hr = devices->GetCount(&count);
    }
    for (UINT i = 0; SUCCEEDED(hr) && (i < count); i++)
    {
        ComPtr<IMMDevice> device;
        hr = devices->Item(i, &device);
        PWSTR id = nullptr;
        if (SUCCEEDED(hr))
        {
            hr = device->GetId(&id);
        }
        if (SUCCEEDED(hr))
        {
            const std::wstring endpoint(id);
            CoTaskMemFree(id);
            if (FindEndpoint(endpoint.c_str()) == nullptr)
            {
                hr = AddEndpoint(endpoint.c_str(), device.Get());
            }
        }
    }
    if (SUCCEEDED(hr))
    {
        SerializePublishVolumeContext();
    }
    return hr;
}

HRESULT VolumeManager::AddEndpoint(PCWSTR endpoint, IMMDevice *device)
{
    auto created = std::make_unique<EndpointVolumeContext>(m_system);
    EndpointVolumeContext& context = *created;
    HRESULT hr = context.Initialize(endpoint);
    if (FAILED(hr))
    {
        return hr;
    }
    {
        const ExclusiveLock lock(m_endpointsLock);
        m_endpoints[endpoint] = std::move(created);
    }
    return CreateVolumeContextForEndpoint(context, endpoint, device);
}

//
// AudioPolicyManagerExtension_DoesVolumeGroupApplyToEndpoint: calls and the ringer have their own volume on the speaker and
// the earpiece of the phone, everything else that is connected has just one.
//
bool VolumeManager::DoesVolumeGroupApplyToEndpoint(const std::wstring& group, IMMDevice *device)
{
    if (group == L"UVCVolumeType_MediaPlusVolume")
    {
        return true;
    }

    static const PROPERTYKEY containerIdKey = {
        {0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2}; // PKEY_Device_ContainerId
    static const GUID computer = {0x00000000, 0x0000, 0x0000, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};

    ComPtr<IPropertyStore> properties;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &properties)))
    {
        return false;
    }
    PROPVARIANT value;
    PropVariantInit(&value);
    const bool internal = SUCCEEDED(properties->GetValue(containerIdKey, &value)) && (value.vt == VT_CLSID) &&
                          (value.puuid != nullptr) && (*value.puuid == computer);
    PropVariantClear(&value);
    return internal;
}

HRESULT VolumeManager::CreateVolumeContextForEndpoint(EndpointVolumeContext& context, PCWSTR endpoint, IMMDevice *device)
{
    ComPtr<IPropertyStore> properties;
    HRESULT hr = device->OpenPropertyStore(STGM_READ, &properties);
    if (FAILED(hr))
    {
        return hr;
    }
    static const PROPERTYKEY friendlyNameKey = {
        {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14}; // PKEY_Device_FriendlyName
    PROPVARIANT value;
    PropVariantInit(&value);
    hr = properties->GetValue(friendlyNameKey, &value);
    if (FAILED(hr))
    {
        return hr;
    }
    if (value.vt == VT_LPWSTR)
    {
        context.FriendlyName = value.pwszVal;
    }
    PropVariantClear(&value);

    VolumeGroups groups;
    for (const auto& entry : m_groups)
    {
        if (DoesVolumeGroupApplyToEndpoint(entry.first, device))
        {
            groups[entry.first] = entry.second->UniquePerEndpoint ? std::make_shared<VolumeGroup>(*entry.second) : entry.second;
        }
    }
    context.SetGroups(std::move(groups));

    hr = properties->GetValue(EndpointVolumeGroupVolumeKey, &value);
    if (SUCCEEDED(hr) && (value.vt == VT_BLOB))
    {
        hr = DeserializeVolumeGroups(value.blob.pBlobData, value.blob.cbSize, endpoint);
        PropVariantClear(&value);
        return hr;
    }
    PropVariantClear(&value);

    //
    // Nothing stored: a new endpoint
    //
    for (const auto& entry : context.Groups)
    {
        VolumeGroup& group = *entry.second;
        UpdateLastRequestedVolumeGroupVolume(endpoint, group.Name.c_str(),
                                             static_cast<float>(group.DefaultVolumeStep) / static_cast<float>(group.Steps));
        bool changed;
        hr = UpdateVolumeForVolumeGroup(endpoint, group.Name.c_str(), changed, NoContext);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

//
// Sets the endpoint to its loudest group, or to that of the call while there is one, and the volume of the modem with it.
//
HRESULT VolumeManager::ReevaluateEndpointAndTelephonyVolume(PCWSTR endpoint, EndpointVolumeContext& context)
{
    float volume = 0.0f;
    for (const auto& entry : context.Groups)
    {
        const VolumeGroup& group = *entry.second;
        if ((group.ActiveStreams != 0) && group.ControlsCellularVolume && m_system.IsCellularCallActive(endpoint))
        {
            volume = group.Volume;
        }
        volume = (std::max)(volume, group.Volume);
    }

    if (volume != context.Volume)
    {
        context.Volume = volume;
        ComPtr<IUnknown> strip;
        HRESULT hr = m_system.GetVolumeStrip(endpoint, &strip);
        if (SUCCEEDED(hr))
        {
            hr = SetStripVolume(strip.Get(), VolumeChangedByGroups, volume);
        }
        if (FAILED(hr))
        {
            return hr;
        }
        for (const auto& entry : context.Groups)
        {
            entry.second->Share = ShareOf(entry.second->Volume, context.Volume);
        }
    }
    return m_system.IsCellularCallActive(endpoint) ? m_system.SetCellularVolume(context.Volume) : S_OK;
}

void VolumeManager::UpdateLastRequestedVolumeGroupVolume(PCWSTR endpoint, PCWSTR name, float volume)
{
    if (endpoint == nullptr)
    {
        for (const auto& entry : m_groups)
        {
            if (!entry.second->UniquePerEndpoint && (entry.second->Name == name))
            {
                entry.second->SetLastRequestedVolume(volume);
                return;
            }
        }
        return;
    }

    std::shared_ptr<VolumeGroup> group;
    {
        const SharedLock lock(m_endpointsLock);
        const EndpointVolumeContext *const context = FindEndpoint(endpoint);
        if (context != nullptr)
        {
            group = context->FindGroup(name);
        }
    }
    if (group != nullptr)
    {
        group->SetLastRequestedVolume(volume);
    }
}

HRESULT VolumeManager::UpdateVolumeForVolumeGroup(PCWSTR endpoint, PCWSTR name, bool& changed, const GUID& changedBy)
{
    changed = false;
    bool perEndpoint = false;

    if (endpoint == nullptr)
    {
        const auto found = std::find_if(m_groups.begin(), m_groups.end(), [name](const VolumeGroups::value_type& entry) {
            return !entry.second->UniquePerEndpoint && (entry.second->Name == name);
        });
        if (found == m_groups.end())
        {
            return E_INVALIDARG;
        }
        VolumeGroup& group = *found->second;
        const Lock lock(group.Section);
        changed = group.Volume != group.LastRequestedVolume;
        group.Volume = group.LastRequestedVolume;
        group.Share = group.LastRequestedVolume;
    }
    else
    {
        EndpointVolumeContext *const context = FindEndpoint(endpoint);
        const std::shared_ptr<VolumeGroup> group = (context != nullptr) ? context->FindGroup(name) : nullptr;
        if (group == nullptr)
        {
            return E_INVALIDARG;
        }
        {
            const Lock lock(group->Section);
            changed = group->Volume != group->LastRequestedVolume;
            group->Volume = group->LastRequestedVolume;
        }
        if (!changed)
        {
            return S_OK;
        }

        const bool byEndpoint = changedBy == VolumeChangedByEndpoint;
        if (byEndpoint)
        {
            //
            // NOT FROM THE PHONE. There the context kept the volume that it had set itself, so the group got its share of the
            // old volume on top of the new one of the endpoint, and was too quiet. Phones hardly noticed, their volume
            // buttons change the groups. Those of a desktop change the endpoint.
            //
            context->Volume = group->Volume;
        }
        group->Share = ShareOf(group->Volume, context->Volume);
        if (!byEndpoint)
        {
            const HRESULT hr = ReevaluateEndpointAndTelephonyVolume(endpoint, *context);
            if (FAILED(hr))
            {
                return hr;
            }
        }
        perEndpoint = group->UniquePerEndpoint;
    }

    if (changed)
    {
        //
        // A volume that could not be stored still applies
        //
        perEndpoint ? PersistPerEndpointVolumeGroupSettings(endpoint) : PersistGlobalVolumeGroupSettings();
    }
    return S_OK;
}

HRESULT VolumeManager::UpdateMuteForVolumeGroup(PCWSTR endpoint, PCWSTR name, bool mute, bool& changed)
{
    changed = false;
    std::shared_ptr<VolumeGroup> group;
    if (endpoint == nullptr)
    {
        for (const auto& entry : m_groups)
        {
            if (!entry.second->UniquePerEndpoint && (entry.second->Name == name))
            {
                group = entry.second;
                break;
            }
        }
    }
    else if (const EndpointVolumeContext *const context = FindEndpoint(endpoint))
    {
        group = context->FindGroup(name);
    }
    if (group == nullptr)
    {
        return E_INVALIDARG;
    }

    changed = group->Mute != mute;
    group->Mute = mute;
    ((endpoint != nullptr) && group->UniquePerEndpoint) ? PersistPerEndpointVolumeGroupSettings(endpoint)
                                                        : PersistGlobalVolumeGroupSettings();
    return S_OK;
}

HRESULT VolumeManager::VolumeGroupVolumeChanged(PCWSTR endpoint, PCWSTR group, bool& changed, const GUID& changedBy)
{
    const HRESULT hr = UpdateVolumeForVolumeGroup(endpoint, group, changed, changedBy);
    changed = changed && SUCCEEDED(hr);
    SerializePublishVolumeContext();
    return hr;
}

HRESULT VolumeManager::VolumeGroupMuteChanged(PCWSTR endpoint, PCWSTR group, bool mute, bool& changed)
{
    const HRESULT hr = UpdateMuteForVolumeGroup(endpoint, group, mute, changed);
    SerializePublishVolumeContext();
    return hr;
}

//
// Balance between two groups, for example a game and its chat
//
void VolumeManager::SetBalance(const BalanceGroup& balance)
{
    if (balance.Balance == 0.0f)
    {
        m_system.NotifyVolumeGroupVolumeChange(nullptr, balance.Primary->Name.c_str(), NoContext, 1.0f);
        m_system.NotifyVolumeGroupVolumeChange(nullptr, balance.Secondary->Name.c_str(), NoContext, 1.0f);
        return;
    }
    const bool towardsPrimary = balance.Balance > 0.0f;
    const VolumeGroup& quieter = towardsPrimary ? *balance.Secondary : *balance.Primary;
    const VolumeGroup& louder = towardsPrimary ? *balance.Primary : *balance.Secondary;
    m_system.NotifyVolumeGroupVolumeChange(nullptr, quieter.Name.c_str(), NoContext, 1.0f - std::fabs(balance.Balance));
    m_system.NotifyVolumeGroupVolumeChange(nullptr, louder.Name.c_str(), NoContext, 1.0f);
}

HRESULT VolumeManager::UpdateBalanceForBalanceGroup(PCWSTR name, float value)
{
    if (!(std::fabs(value) <= 1.0f))
    {
        return E_INVALIDARG;
    }
    bool found = false;
    for (const auto& balance : m_balanceGroups)
    {
        if (balance->Name == name)
        {
            const bool apply = (balance->Balance != value) && (balance->Primary->ActiveStreams != 0);
            balance->Balance = value;
            if (apply)
            {
                SetBalance(*balance);
            }
            found = true;
        }
    }
    return found ? S_OK : E_INVALIDARG;
}

//
// CVolumeManager::StreamAppliesToVolumeGroup
//
bool StreamFilter::Includes(IUnknown *process, EDataFlow flow, ULONG category) const
{
    if ((flow != eRender) || (category >= AudioCategoryCount) || !Categories[category])
    {
        return false;
    }
    const bool backgroundAudio =
        (process != nullptr) && (CallSlot<BOOL>(process, AudioProcess::IsBackgroundAudioCapable) ||
                                 CallSlot<BOOL>(process, AudioProcess::IsBackgroundAudioTask));
    return ApplicationTypes[backgroundAudio ? 1 : 0];
}

void VolumeManager::HandleStreamStateChanged(IUnknown *process, PCWSTR endpoint, ULONG category, EDataFlow flow,
                                             AudioStreamState state)
{
    EndpointVolumeContext *const context = FindEndpoint(endpoint);
    if ((flow != eRender) || (context == nullptr))
    {
        return;
    }
    for (const auto& entry : context->Groups)
    {
        VolumeGroup& group = *entry.second;
        if (!group.Streams.Includes(process, flow, category))
        {
            continue;
        }
        const std::shared_ptr<BalanceGroup> balance = group.Balance.lock();
        if (state == AudioStreamActive)
        {
            if (group.InGracePeriod)
            {
                group.InGracePeriod = false;
                group.GracePeriod.reset();
                group.ActiveStreams = 0;
            }
            if ((group.ActiveStreams == 0) && (balance != nullptr))
            {
                SetBalance(*balance);
            }
            group.ActiveStreams++;
        }
        else if (group.ActiveStreams == 1)
        {
            //
            // The count stays 1 until the time is up
            //
            group.InGracePeriod = true;
            m_system.BeginGracePeriod(endpoint, group.Name.c_str(), GracePeriodMilliseconds, group.GracePeriod);
            if (balance != nullptr)
            {
                m_system.NotifyVolumeGroupVolumeChange(nullptr, balance->Primary->Name.c_str(), NoContext, 1.0f);
                m_system.NotifyVolumeGroupVolumeChange(nullptr, balance->Secondary->Name.c_str(), NoContext, 1.0f);
            }
        }
        else
        {
            group.ActiveStreams--;
        }
    }
    SerializePublishVolumeContext();
}

void VolumeManager::GracePeriodExpired(PCWSTR endpoint, PCWSTR name)
{
    const EndpointVolumeContext *const context = FindEndpoint(endpoint);
    const std::shared_ptr<VolumeGroup> group = (context != nullptr) ? context->FindGroup(name) : nullptr;
    if (group != nullptr)
    {
        group->ActiveStreams = 0;
        group->InGracePeriod = false;
        SerializePublishVolumeContext();
    }
}

void VolumeManager::HandleDefaultRenderDeviceChanged(PCWSTR endpoint)
{
    m_hasDefaultEndpoint = endpoint != nullptr;
    m_defaultEndpoint = m_hasDefaultEndpoint ? endpoint : L"";
    SerializePublishVolumeContext();
}

HRESULT VolumeManager::HandleRenderEndpointStateChanged(PCWSTR endpoint, bool active)
{
    bool known = FindEndpoint(endpoint) != nullptr;
    if (active && !known)
    {
        ComPtr<IMMDevice> device;
        HRESULT hr = m_system.Enumerator()->GetDevice(endpoint, &device);
        if (SUCCEEDED(hr))
        {
            hr = AddEndpoint(endpoint, device.Get());
        }
        if (FAILED(hr))
        {
            return hr;
        }
        known = true;
    }
    if (known)
    {
        SerializePublishVolumeContext();
    }
    return S_OK;
}

//
// CVolumeManager::GetPolicyVolume without the volume of the stream class, which Windows still has
//
float VolumeManager::GetVolumeGroupShare(IUnknown *client)
{
    std::shared_ptr<const StreamVolumes> volumes;
    {
        const SharedLock lock(m_streamVolumesLock);
        volumes = m_streamVolumes;
    }

    const PCWSTR endpoint = CallSlot<PCWSTR>(client, StreamVolumeClient::GetEndpointId);
    if ((volumes == nullptr) || (endpoint == nullptr))
    {
        return 1.0f;
    }
    const auto found = volumes->find(endpoint);
    if (found == volumes->end())
    {
        return 1.0f;
    }
    ComPtr<IUnknown> process;
    if (FAILED(CallSlot<HRESULT>(client, StreamVolumeClient::GetProcess, process.GetAddressOf())))
    {
        return 1.0f;
    }
    const ULONG category = CallSlot<ULONG>(client, StreamVolumeClient::GetCategory);
    const EDataFlow flow = CallSlot<EDataFlow>(client, StreamVolumeClient::GetDataFlow);

    float share = 1.0f;
    for (const StreamVolume& volume : found->second)
    {
        if (volume.Streams.Includes(process.Get(), flow, category))
        {
            share *= volume.Share;
        }
    }
    return share;
}

void VolumeManager::UpdateStreamVolumes()
{
    const auto volumes = std::make_shared<StreamVolumes>();
    for (const auto& endpoint : m_endpoints)
    {
        std::vector<StreamVolume>& groups = (*volumes)[endpoint.first];
        for (const auto& entry : endpoint.second->Groups)
        {
            const VolumeGroup& group = *entry.second;
            groups.push_back({group.Streams, group.Mute ? 0.0f : group.Share});
        }
    }
    const ExclusiveLock lock(m_streamVolumesLock);
    m_streamVolumes = volumes;
}

namespace
{
//
// What WNF_AUDC_VOLUME_CONTEXT holds, all of it one after another without gaps. Always 4096 bytes, the rest is 0.
//
class VolumeContextWriter
{
    BYTE m_data[4096] = {};
    ULONG m_used = 0;

public:
    const BYTE *Data() const
    {
        return m_data;
    }

    bool Skip(ULONG size)
    {
        if (size > sizeof(m_data) - m_used)
        {
            return false;
        }
        m_used += size;
        return true;
    }

    bool Write(const void *data, ULONG size)
    {
        const ULONG offset = m_used;
        if (!Skip(size))
        {
            return false;
        }
        memcpy(m_data + offset, data, size);
        return true;
    }

    bool Number(ULONG value)
    {
        return Write(&value, sizeof(value));
    }

    bool Text(const std::wstring& text, ULONG size)
    {
        const ULONG used = static_cast<ULONG>((std::min)(text.size(), size / sizeof(wchar_t) - 1) * sizeof(wchar_t));
        return Write(text.c_str(), used) && Skip(size - used);
    }

    void Replace(ULONG offset, ULONG value)
    {
        memcpy(m_data + offset, &value, sizeof(value));
    }
};

//
// Which of the groups the volume control shows, and which one the volume buttons change
//
void ChooseDisplayedGroups(const VolumeGroups& groups, ULONG& shown, ULONG& active)
{
    int chosen = -1;
    bool exclusive = false;
    ULONG mostStreams = 0;
    ULONG priority = 0xFFFF;
    int i = 0;
    for (const auto& entry : groups)
    {
        VolumeGroup& group = *entry.second;
        group.Displayed = false;
        if (group.ActiveStreams != 0)
        {
            if (group.ExclusiveDisplayWhenActive && group.Balance.expired())
            {
                exclusive = true;
                priority = group.Priority;
                chosen = i;
            }
            else if (group.ActiveStreams > mostStreams)
            {
                mostStreams = group.ActiveStreams;
                priority = group.Priority;
                chosen = i;
            }
            else if ((group.ActiveStreams == mostStreams) && (group.Priority < priority))
            {
                priority = group.Priority;
                chosen = i;
            }
        }
        if (group.DefaultDisplay && (chosen == -1))
        {
            priority = group.Priority;
            chosen = i;
        }
        i++;
    }

    shown = 0;
    active = 0;
    i = 0;
    for (const auto& entry : groups)
    {
        VolumeGroup& group = *entry.second;
        const bool isChosen = i++ == chosen;
        group.Displayed = exclusive ? (group.ExclusiveDisplayWhenActive && isChosen)
                                    : (!group.ExclusiveDisplayWhenActive && (!group.DisplayOnlyWhenActive || isChosen));
        if (group.Displayed)
        {
            if (isChosen)
            {
                active = shown;
            }
            shown++;
        }
    }
}
}

//
// For the volume control of the shell. Every change ends here.
//
HRESULT VolumeManager::SerializePublishVolumeContext()
{
    UpdateStreamVolumes();
    if (m_endpoints.empty())
    {
        return S_OK;
    }

    VolumeContextWriter writer;
    bool fits = writer.Number(1) && writer.Number(static_cast<ULONG>(m_endpoints.size()));
    constexpr ULONG activeEndpointOffset = 2 * sizeof(ULONG);
    fits = fits && writer.Number(0);

    std::vector<ULONG> scores;
    ULONG defaultIndex = 0;
    for (const auto& endpoint : m_endpoints)
    {
        const EndpointVolumeContext& context = *endpoint.second;
        if (m_hasDefaultEndpoint && (endpoint.first == m_defaultEndpoint))
        {
            defaultIndex = static_cast<ULONG>(scores.size());
        }
        ULONG shown;
        ULONG active;
        ChooseDisplayedGroups(context.Groups, shown, active);
        fits = fits && writer.Text(endpoint.first, 112) && writer.Text(context.FriendlyName, 128) && writer.Number(shown) &&
               writer.Number(active);

        ULONG score = ULONG_MAX;
        for (const auto& entry : context.Groups)
        {
            const VolumeGroup& group = *entry.second;
            if (!group.Displayed)
            {
                continue;
            }
            fits = fits && writer.Text(group.Name, 128) && writer.Text(group.FriendlyName, 128) &&
                   writer.Write(&group.Volume, sizeof(group.Volume)) && writer.Number(group.Mute) &&
                   writer.Write(&group.Steps, sizeof(WORD)) && writer.Write(&group.GlyphMuted, sizeof(WORD)) &&
                   writer.Write(&group.GlyphUnmuted, sizeof(WORD)) &&
                   writer.Write(&group.GlyphMutedVibrateOff, sizeof(WORD)) &&
                   writer.Write(&group.GlyphMutedVibrateOn, sizeof(WORD)) &&
                   writer.Number(group.ExclusiveDisplayWhenActive) && writer.Number(group.IsLinkedToSystemRingerToggle) &&
                   writer.Number(group.IsDefaultMediaVolumeGroup);
            if (group.ActiveStreams != 0)
            {
                score = (std::min)(score, 1000 * (group.Priority + 1) - group.ActiveStreams);
            }
        }
        scores.push_back(score);
    }
    if (!fits)
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    ULONG activeEndpoint = defaultIndex;
    for (ULONG i = 0; i < scores.size(); i++)
    {
        if (scores[i] < scores[activeEndpoint])
        {
            activeEndpoint = i;
        }
    }
    writer.Replace(activeEndpointOffset, activeEndpoint);
    m_system.PublishVolumeContext(writer.Data(), 4096);
    return S_OK;
}
