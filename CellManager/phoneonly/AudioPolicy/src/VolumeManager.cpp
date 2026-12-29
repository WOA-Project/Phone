/*++

Module Name:

    VolumeManager.cpp

Abstract:

    The volume groups from onecorepolicymanager\volumemanager.cpp,
    endpointvolumecontext.cpp and cellularcallmanager.cpp. See
    research/notes/VOLUMES.md for the source builds and the boundary with the
    Windows audio service.

--*/

#include "VolumePolicy.h"
#include <new>

namespace PhoneAudio
{
namespace
{
//
// andpolicymanagerext!IsInternalConnectedDevice, PKEY_Device_ContainerId (VT_CLSID).
//
const GUID Internal = {0, 0, 0, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
const GUID EndpointWrite = {0x68f64c3d, 0x67cc, 0x4e8b, {0xa1, 0x7f, 0x3f, 0xa6, 0x4e, 0xaa, 0x47, 0x61}};

float Share(float gain, float master)
{
    if (master == 0.0f)
    {
        return 0.0f;
    }

    return gain >= master ? 1.0f : gain / master;
}
}

HRESULT CVolumeManager::AddEndpoint(PCWSTR id, PCWSTR name, const GUID *containerId)
{
    if (!id || !*id || wcsnlen(id, 56) == 56 || FindEndpoint(id) ||
        (m_categories != CategoryTable::Phone && m_categories != CategoryTable::DesktopWithSpeech))
    {
        return E_INVALIDARG;
    }

    try
    {
        m_endpoints.emplace_back();
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }

    auto& endpoint = m_endpoints.back();
    wcscpy_s(endpoint.m_id, id);
    if (name)
    {
        wcsncpy_s(endpoint.m_name, name, _TRUNCATE);
    }

    //
    // AudioPolicyManagerExtension_DoesVolumeGroupApplyToEndpoint allows
    // just MediaPlus on external devices.
    //
    endpoint.m_count = containerId && IsEqualGUID(*containerId, Internal) ? GroupCount : 1;
    endpoint.m_categories = m_categories;
    for (size_t i = 0; i < endpoint.m_count; ++i)
    {
        const auto& policy = Groups[i];
        auto& group = endpoint.m_groups[i];
        group.Gain = group.Requested = static_cast<float>(policy.DefaultStep) / policy.Steps;
    }

    VolumeChange initial;
    endpoint.ReevaluateEndpointAndTelephonyVolume(initial);
    return S_OK;
}

HRESULT CVolumeManager::RemoveEndpoint(PCWSTR id)
{
    for (auto it = m_endpoints.begin(); it != m_endpoints.end(); ++it)
    {
        if (id && wcscmp(it->Id(), id) == 0)
        {
            m_endpoints.erase(it);
            return S_OK;
        }
    }

    return E_INVALIDARG;
}

CEndpointVolumeContext *CVolumeManager::FindEndpoint(PCWSTR id)
{
    return const_cast<CEndpointVolumeContext *>(static_cast<const CVolumeManager&>(*this).FindEndpoint(id));
}

const CEndpointVolumeContext *CVolumeManager::FindEndpoint(PCWSTR id) const
{
    for (const auto& endpoint : m_endpoints)
    {
        if (id && wcscmp(endpoint.Id(), id) == 0)
        {
            return &endpoint;
        }
    }

    return nullptr;
}

void CVolumeManager::ClearStreamActivity()
{
    for (auto& endpoint : m_endpoints)
    {
        for (auto& group : endpoint.m_groups)
        {
            group.ActiveStreams = 0;
            group.Expires = 0;
        }
    }
}

size_t CEndpointVolumeContext::FindIndex(PCWSTR group) const
{
    for (size_t i = 0; i < m_count; ++i)
    {
        if (group && wcscmp(Groups[i].Id, group) == 0)
        {
            return i;
        }
    }

    return m_count;
}

const VolumeGroup *CEndpointVolumeContext::FindGroup(PCWSTR group) const
{
    const size_t i = FindIndex(group);
    return i == m_count ? nullptr : &m_groups[i];
}

bool CEndpointVolumeContext::StreamAppliesToVolumeGroup(size_t index, unsigned category, unsigned dataFlow) const
{
    //
    // All three original keys omit AudioApplicationType, so +85 and +86 both stay true.
    //
    return dataFlow == 0 && category < static_cast<unsigned>(m_categories) &&
           (Groups[index].Categories & (1u << category)) != 0;
}

float CEndpointVolumeContext::GetPolicyVolume(unsigned category, unsigned dataFlow) const
{
    float gain = 1.0f;
    for (size_t i = 0; i < m_count; ++i)
    {
        if (StreamAppliesToVolumeGroup(i, category, dataFlow))
        {
            gain *= m_groups[i].Muted ? 0.0f : m_groups[i].Share;
        }
    }

    return gain;
}

void CVolumeManager::ApplyPolicyVolume(PCWSTR id, unsigned category, unsigned dataFlow,
                                       StreamCategoryPolicyVolumes& volumes) const
{
    //
    // After a successful desktop GetPolicyVolumeForStreamClass. Leave an existing policy intact.
    //
    if (!id || volumes.GroupMute || volumes.GroupGain != 1.0f)
    {
        return;
    }

    for (const auto& endpoint : m_endpoints)
    {
        if (wcscmp(endpoint.Id(), id) == 0)
        {
            volumes.GroupGain = endpoint.GetPolicyVolume(category, dataFlow);
            return;
        }
    }
}

void CEndpointVolumeContext::UpdateShares()
{
    for (size_t i = 0; i < m_count; ++i)
    {
        m_groups[i].Share = Share(m_groups[i].Gain, m_master);
    }
}

//
// During an active cellular call the call group controls the master level. Otherwise use the
// highest group gain, including muted groups.
//
void CEndpointVolumeContext::ReevaluateEndpointAndTelephonyVolume(VolumeChange& change)
{
    float master = 0.0f;
    for (size_t i = 0; i < m_count; ++i)
    {
        const auto& group = m_groups[i];
        if (group.ActiveStreams && Groups[i].ControlsCellularVolume && m_calls)
        {
            master = group.Gain;
            break;
        }

        if (master < group.Gain)
        {
            master = group.Gain;
        }
    }

    if (m_master != master)
    {
        m_master = master;
        change.SetEndpoint = true;
        UpdateShares();
    }

    change.Master = master;
    change.SetTelephony = m_calls != 0;
}

HRESULT CEndpointVolumeContext::UpdateLastRequestedVolumeGroupVolume(PCWSTR group, float gain)
{
    const size_t i = FindIndex(group);
    if (i == m_count || !ValidGain(gain))
    {
        return E_INVALIDARG;
    }

    m_groups[i].Requested = gain;
    return S_OK;
}

HRESULT CEndpointVolumeContext::VolumeGroupVolumeChanged(PCWSTR group, VolumeChange& change)
{
    change = {};
    const size_t i = FindIndex(group);
    if (i == m_count)
    {
        return E_INVALIDARG;
    }

    auto& state = m_groups[i];
    if (state.Gain != state.Requested)
    {
        state.Gain = state.Requested;
        state.Share = Share(state.Gain, m_master);
        ReevaluateEndpointAndTelephonyVolume(change);
        change.RecalculateRender = true;
        change.Persist = true;
    }

    return S_OK;
}

HRESULT CEndpointVolumeContext::VolumeGroupMuteChanged(PCWSTR group, bool mute, VolumeChange& change)
{
    change = {};
    const size_t i = FindIndex(group);
    if (i == m_count)
    {
        return E_INVALIDARG;
    }

    change.RecalculateRender = m_groups[i].Muted != mute;
    change.Persist = true;
    m_groups[i].Muted = mute;
    return S_OK;
}

HRESULT CEndpointVolumeContext::OnEndpointVolumeChanged(REFGUID context, float gain, bool mute,
                                                        VolumeChange& change)
{
    change = {};
    if (m_count != 1 || IsEqualGUID(context, EndpointWrite))
    {
        return S_FALSE;
    }

    if (!ValidGain(gain))
    {
        return E_INVALIDARG;
    }

    //
    // Combine gain and mute from the endpoint notification. The device
    // has already changed its master level. A write here would feed back.
    //
    auto& state = m_groups[0];
    change.RecalculateRender = state.Gain != gain || state.Muted != mute;
    change.Persist = true;

    change.Master = m_master = gain;
    state.Gain = state.Requested = gain;
    state.Muted = mute;
    UpdateShares();
    return S_OK;
}

HRESULT CEndpointVolumeContext::LoadPersistedVolumeContextForEndpoint(const BYTE *buffer, size_t size,
                                                                      float currentGain, bool currentMute,
                                                                      VolumeChange& change)
{
    change = {};
    if (!ValidGain(currentGain) || (!buffer && size))
    {
        return E_INVALIDARG;
    }

    if (buffer)
    {
        const HRESULT hr = DeserializeVolumeGroups(buffer, size);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (m_count == 1)
    {
        //
        // 19041 starts single-group endpoints from the device. Never write the 20/30 default over it.
        //
        const GUID initial = {};
        return OnEndpointVolumeChanged(initial, currentGain, currentMute, change);
    }

    change.Master = m_master;
    change.SetEndpoint = currentGain != m_master;
    change.Persist = !buffer;
    return S_OK;
}

HRESULT CEndpointVolumeContext::OnCellularCallStateChanged(bool starting)
{
    if (starting)
    {
        if (m_calls == MAXDWORD)
        {
            return E_UNEXPECTED;
        }

        ++m_calls;
    }
    else
    {
        if (!m_calls)
        {
            return E_UNEXPECTED;
        }

        --m_calls;
    }

    return S_OK;
}

//
// Keep the last stream active for five seconds. A new stream in the same group cancels the
// grace period.
//
HRESULT CEndpointVolumeContext::HandleStreamStateChanged(unsigned category, unsigned dataFlow, bool starting,
                                                         ULONGLONG nowMs)
{
    for (size_t i = 0; i < m_count; ++i)
    {
        if (!StreamAppliesToVolumeGroup(i, category, dataFlow))
        {
            continue;
        }

        auto& group = m_groups[i];
        if (starting)
        {
            if (group.ActiveStreams == MAXDWORD)
            {
                return E_UNEXPECTED;
            }

            if (group.Expires)
            {
                group.Expires = 0;
                group.ActiveStreams = 0;
            }

            ++group.ActiveStreams;
        }
        else if (!group.ActiveStreams || group.Expires)
        {
            return S_FALSE;
        }
        else if (group.ActiveStreams == 1)
        {
            group.Expires = nowMs + 5000;
        }
        else
        {
            --group.ActiveStreams;
        }

        //
        // The three category sets are disjoint.
        //
        return S_OK;
    }

    return S_FALSE;
}

bool CEndpointVolumeContext::OnEPCtxVolumeReevalGracePeriodExpired(ULONGLONG nowMs)
{
    bool changed = false;
    for (size_t i = 0; i < m_count; ++i)
    {
        auto& group = m_groups[i];
        if (group.Expires && nowMs >= group.Expires)
        {
            group.ActiveStreams = 0;
            group.Expires = 0;
            changed = true;
        }
    }

    return changed;
}
}
