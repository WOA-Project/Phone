/*++

Module Name:

    VolumeReader.h

Abstract:

    Reads a copy of the visible volume groups and selections in the AudioSes contextual
    volume state. The caller supplies the packet.

--*/

#pragma once

#include "VolumeManager.h"
#include <vector>

namespace PhoneAudio
{
struct VolumeGroupInfo
{
    WCHAR Id[64];
    WCHAR Name[64];
    float Gain;
    bool Muted;
    WORD Steps;
    WORD MutedGlyph;
    WORD UnmutedGlyph;
    WORD VibrateOff;
    WORD VibrateOn;
    bool Exclusive;
    bool LinkedToRinger;
    bool DefaultMedia;
};

struct VolumeEndpointInfo
{
    WCHAR Id[56];
    WCHAR Name[64];
    DWORD Selected = MAXDWORD;
    std::vector<VolumeGroupInfo> Groups;

    const VolumeGroupInfo *SelectedGroup() const;
    const VolumeGroupInfo *FindGroup(PCWSTR id) const;
};

class VolumeReader
{
public:
    //
    // The owner serializes updates and reads. Only S_OK replaces the snapshot and invalidates
    // its pointers.
    //
    HRESULT UpdateCtxVolumeState(const BYTE *packet, size_t size);

    const std::vector<VolumeEndpointInfo>& Endpoints() const { return m_endpoints; }
    DWORD SelectedIndex() const { return m_selected; }

    const VolumeEndpointInfo *SelectedEndpoint() const;
    const VolumeEndpointInfo *FindEndpoint(PCWSTR id) const;
    const VolumeGroupInfo *FindGroup(PCWSTR endpointId, PCWSTR groupId) const;

private:
    std::vector<VolumeEndpointInfo> m_endpoints;
    DWORD m_selected = MAXDWORD;
};
}
