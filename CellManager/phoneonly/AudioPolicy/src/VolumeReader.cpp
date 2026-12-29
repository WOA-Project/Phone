/*++

Module Name:

    VolumeReader.cpp

Abstract:

    Reads version 1 of the packet consumed by
    AudioSes!AudioPolicyConfig::UpdateCtxVolumeState. The records have no padding. A DWORD
    after the five WORDs can be unaligned. See research/tools/volumecontext.py for the field
    offsets.

--*/

#include "VolumeReader.h"
#include "VolumePolicy.h"
#include <new>
#include <utility>

namespace PhoneAudio
{
namespace
{
constexpr size_t EndpointBytes = 248;
constexpr size_t GroupBytes = 286;

static_assert(sizeof(WCHAR) == 2 && sizeof(float) == 4, "Windows volume formats");

template <typename Item>
const Item *FindById(const std::vector<Item>& items, PCWSTR id)
{
    for (const auto& item : items)
    {
        if (id && wcscmp(item.Id, id) == 0)
        {
            return &item;
        }
    }

    return nullptr;
}

struct Cursor
{
    const BYTE *Next;
    size_t Remaining;

    template <typename T>
    bool Read(T& value)
    {
        if (sizeof(value) > Remaining)
        {
            return false;
        }

        memcpy(&value, Next, sizeof(value));
        Next += sizeof(value);
        Remaining -= sizeof(value);
        return true;
    }

    template <size_t Count>
    bool Text(WCHAR (&field)[Count])
    {
        if (!Read(field) || field[Count - 1] != 0)
        {
            return false;
        }

        //
        // The publisher starts with zeros and copies at most Count - 1 characters.
        //
        for (size_t i = 1; i < Count; ++i)
        {
            if (!field[i - 1] && field[i])
            {
                return false;
            }
        }

        return true;
    }

    bool Flag(bool& value)
    {
        DWORD flag;
        if (!Read(flag) || flag > 1)
        {
            return false;
        }

        value = flag != 0;
        return true;
    }

    bool Group(VolumeGroupInfo& group)
    {
        return Text(group.Id) && *group.Id && Text(group.Name) && Read(group.Gain) && ValidGain(group.Gain) &&
               Flag(group.Muted) && Read(group.Steps) && group.Steps && Read(group.MutedGlyph) &&
               Read(group.UnmutedGlyph) && Read(group.VibrateOff) && Read(group.VibrateOn) &&
               Flag(group.Exclusive) && Flag(group.LinkedToRinger) && Flag(group.DefaultMedia);
    }

    bool Endpoint(VolumeEndpointInfo& endpoint)
    {
        DWORD count;
        if (!Text(endpoint.Id) || !*endpoint.Id || !Text(endpoint.Name) || !Read(count) ||
            !Read(endpoint.Selected) || endpoint.Selected >= count || count > Remaining / GroupBytes)
        {
            return false;
        }

        endpoint.Groups.reserve(count);

        for (DWORD i = 0; i < count; ++i)
        {
            VolumeGroupInfo group;
            if (!Group(group) || (group.Exclusive && count != 1) || endpoint.FindGroup(group.Id))
            {
                return false;
            }

            endpoint.Groups.push_back(group);
        }

        return true;
    }
};
}

HRESULT VolumeReader::UpdateCtxVolumeState(const BYTE *packet, size_t size)
{
    if (!packet || size != ContextBytes)
    {
        return E_INVALIDARG;
    }

    Cursor cursor = {packet, size};
    DWORD version, count, selected;
    if (!cursor.Read(version) || version != 1 || !cursor.Read(count) || !cursor.Read(selected) ||
        selected >= count || count > cursor.Remaining / (EndpointBytes + GroupBytes))
    {
        return E_INVALIDARG;
    }

    //
    // Both counts are bounded before allocation. Each visible endpoint has at least one
    // selected group.
    //
    try
    {
        std::vector<VolumeEndpointInfo> endpoints;
        endpoints.reserve(count);

        for (DWORD i = 0; i < count; ++i)
        {
            VolumeEndpointInfo endpoint;
            if (!cursor.Endpoint(endpoint) || FindById(endpoints, endpoint.Id))
            {
                return E_INVALIDARG;
            }

            endpoints.push_back(std::move(endpoint));
        }

        //
        // The unused tail of the fixed-size packet must be zero.
        //
        for (size_t i = 0; i < cursor.Remaining; ++i)
        {
            if (cursor.Next[i])
            {
                return E_INVALIDARG;
            }
        }

        m_endpoints.swap(endpoints);
        m_selected = selected;
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }

    return S_OK;
}

const VolumeGroupInfo *VolumeEndpointInfo::SelectedGroup() const
{
    return Selected < Groups.size() ? &Groups[Selected] : nullptr;
}

const VolumeGroupInfo *VolumeEndpointInfo::FindGroup(PCWSTR id) const
{
    return FindById(Groups, id);
}

const VolumeEndpointInfo *VolumeReader::SelectedEndpoint() const
{
    return m_selected < m_endpoints.size() ? &m_endpoints[m_selected] : nullptr;
}

const VolumeEndpointInfo *VolumeReader::FindEndpoint(PCWSTR id) const
{
    return FindById(m_endpoints, id);
}

const VolumeGroupInfo *VolumeReader::FindGroup(PCWSTR endpointId, PCWSTR groupId) const
{
    const auto *endpoint = FindEndpoint(endpointId);
    return endpoint ? endpoint->FindGroup(groupId) : nullptr;
}
}
