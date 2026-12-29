/*++

Module Name:

    VolumeData.cpp

Abstract:

    Stores all volume groups in the endpoint property. AudioSes reads the
    visible groups and the current selection from a separate 4096-byte
    contextual volume packet.

--*/

#include "VolumePolicy.h"

namespace PhoneAudio
{
namespace
{
static_assert(sizeof(WCHAR) == 2 && sizeof(float) == 4, "Windows volume formats");

#pragma pack(push, 1)
struct ContextHeader
{
    DWORD Version;
    DWORD Endpoints;
    DWORD Selected;
};

struct EndpointHeader
{
    WCHAR Id[56];
    WCHAR Name[64];
    DWORD Groups;
    DWORD Selected;
};

struct GroupRecord
{
    WCHAR Id[64];
    WCHAR Name[64];
    float Gain;
    DWORD Muted;
    WORD Steps;
    WORD MutedGlyph;
    WORD UnmutedGlyph;
    WORD VibrateOff;
    WORD VibrateOn;
    DWORD Exclusive;
    DWORD LinkedToRinger;
    DWORD DefaultMedia;
};
#pragma pack(pop)

static_assert(sizeof(ContextHeader) == 12 && sizeof(EndpointHeader) == 248 && sizeof(GroupRecord) == 286,
              "UpdateCtxVolumeState layout");

struct SavedGroup
{
    float Gain;
    DWORD Muted;
    DWORD NameBytes;
};

static_assert(sizeof(SavedGroup) == 12, "Unpadded endpoint property entry");

DWORD NameBytes(PCWSTR name)
{
    return static_cast<DWORD>((wcslen(name) + 1) * sizeof(WCHAR));
}

//
// Keep all bytes after the terminator zero even with the debug CRT's fill pattern.
//
template <size_t Count>
void CopyField(WCHAR (&field)[Count], PCWSTR source)
{
    memcpy(field, source, wcsnlen(source, Count - 1) * sizeof(WCHAR));
}

bool Visible(size_t index, size_t selected)
{
    if (Groups[selected].ExclusiveDisplayWhenActive)
    {
        return index == selected;
    }

    return !Groups[index].DisplayOnlyWhenActive || index == selected;
}
}

//
// Calculate the size of the endpoint property before writing any records. Include groups
// hidden in the volume window.
//
HRESULT CEndpointVolumeContext::SerializeVolumeGroups(BYTE *buffer, size_t capacity, size_t& used) const
{
    const DWORD header[] = {1, static_cast<DWORD>(m_count)};
    used = sizeof(header);
    for (size_t i = 0; i < m_count; ++i)
    {
        used += sizeof(SavedGroup) + NameBytes(Groups[i].Id);
    }

    if (!buffer || capacity < used)
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }

    memcpy(buffer, header, sizeof(header));
    buffer += sizeof(header);
    for (size_t i = 0; i < m_count; ++i)
    {
        const auto& group = m_groups[i];
        const SavedGroup entry = {group.Gain, static_cast<DWORD>(group.Muted), NameBytes(Groups[i].Id)};
        memcpy(buffer, &entry, sizeof(entry));
        buffer += sizeof(entry);
        memcpy(buffer, Groups[i].Id, entry.NameBytes);
        buffer += entry.NameBytes;
    }

    return S_OK;
}

HRESULT CEndpointVolumeContext::DeserializeVolumeGroups(const BYTE *buffer, size_t size)
{
    //
    // The records may be unaligned. Check every length and name before
    // committing the saved gains and mute states.
    //
    DWORD header[2];
    if (!buffer || size < sizeof(header))
    {
        return E_INVALIDARG;
    }

    memcpy(header, buffer, sizeof(header));
    if (header[0] != 1 || header[1] > m_count)
    {
        return E_INVALIDARG;
    }

    buffer += sizeof(header);
    size -= sizeof(header);

    bool seen[GroupCount] = {};
    SavedGroup values[GroupCount] = {};
    for (DWORD record = 0; record < header[1]; ++record)
    {
        SavedGroup entry;
        if (size < sizeof(entry))
        {
            return E_INVALIDARG;
        }

        memcpy(&entry, buffer, sizeof(entry));
        buffer += sizeof(entry);
        size -= sizeof(entry);
        if (entry.NameBytes > size || !ValidGain(entry.Gain))
        {
            return E_INVALIDARG;
        }

        size_t i = 0;
        while (i < m_count && (NameBytes(Groups[i].Id) != entry.NameBytes ||
                              memcmp(buffer, Groups[i].Id, entry.NameBytes) != 0))
        {
            ++i;
        }

        if (i == m_count || seen[i])
        {
            return E_INVALIDARG;
        }

        seen[i] = true;
        values[i] = entry;
        buffer += entry.NameBytes;
        size -= entry.NameBytes;
    }

    if (size != 0)
    {
        return E_INVALIDARG;
    }

    for (size_t i = 0; i < m_count; ++i)
    {
        if (seen[i])
        {
            auto& group = m_groups[i];
            group.Requested = group.Gain = values[i].Gain;
            group.Muted = values[i].Muted != 0;
        }
    }

    VolumeChange initial;
    ReevaluateEndpointAndTelephonyVolume(initial);
    UpdateShares();
    return S_OK;
}

//
// An active exclusive group takes precedence. Otherwise use stream count, then group
// priority, falling back to the default when idle.
//
size_t CEndpointVolumeContext::DisplayGroup() const
{
    size_t selected = 0;
    for (size_t i = 0; i < m_count; ++i)
    {
        const DWORD active = m_groups[i].ActiveStreams;
        if (active && Groups[i].ExclusiveDisplayWhenActive)
        {
            return i;
        }

        const DWORD current = m_groups[selected].ActiveStreams;
        if (active > current || (active && active == current && Groups[i].Priority < Groups[selected].Priority) ||
            (!current && Groups[i].DefaultDisplay))
        {
            selected = i;
        }
    }

    return selected;
}

//
// Build the contextual volume packet privately. AudioSes requires a complete set of endpoint
// and group records.
//
HRESULT CVolumeManager::SerializeEVC(PCWSTR defaultId, BYTE (&packet)[ContextBytes]) const
{
    if (m_endpoints.empty())
    {
        return S_FALSE;
    }

    BYTE output[ContextBytes] = {};
    ContextHeader header = {1, 0, 0};
    size_t used = sizeof(header);
    DWORD best = MAXDWORD;
    for (const auto& endpoint : m_endpoints)
    {
        if (sizeof(EndpointHeader) > sizeof(output) - used)
        {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        const size_t start = used;
        used += sizeof(EndpointHeader);
        EndpointHeader item = {};
        CopyField(item.Id, endpoint.m_id);
        CopyField(item.Name, endpoint.m_name);

        const size_t selected = endpoint.DisplayGroup();
        DWORD score = MAXDWORD;
        for (size_t i = 0; i < endpoint.m_count; ++i)
        {
            if (!Visible(i, selected))
            {
                continue;
            }

            if (sizeof(GroupRecord) > sizeof(output) - used)
            {
                return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            }

            if (i == selected)
            {
                item.Selected = item.Groups;
            }

            ++item.Groups;

            const auto& group = endpoint.m_groups[i];
            const auto& policy = Groups[i];
            if (group.ActiveStreams)
            {
                const DWORD rank = 1000 * (policy.Priority + 1) - group.ActiveStreams;
                if (rank < score)
                {
                    score = rank;
                }
            }

            GroupRecord record = {};
            CopyField(record.Id, policy.Id);
            CopyField(record.Name, policy.FriendlyName);
            record.Gain = group.Gain;
            record.Muted = group.Muted;
            record.Steps = policy.Steps;
            record.MutedGlyph = policy.MutedGlyph;
            record.UnmutedGlyph = policy.UnmutedGlyph;
            record.VibrateOff = MutedVibrateOff;
            record.VibrateOn = MutedVibrateOn;
            record.Exclusive = policy.ExclusiveDisplayWhenActive;
            record.LinkedToRinger = policy.LinkedToRinger;
            record.DefaultMedia = policy.DefaultMedia;
            memcpy(output + used, &record, sizeof(record));
            used += sizeof(record);
        }

        memcpy(output + start, &item, sizeof(item));
        if (score < best || (score == best && defaultId && wcscmp(defaultId, item.Id) == 0))
        {
            best = score;
            header.Selected = header.Endpoints;
        }

        ++header.Endpoints;
    }

    memcpy(output, &header, sizeof(header));
    memcpy(packet, output, sizeof(output));
    return S_OK;
}
}
