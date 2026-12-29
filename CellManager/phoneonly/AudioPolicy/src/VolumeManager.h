/*++

Module Name:

    VolumeManager.h

Abstract:

    The three volume groups of Phone. The owner serializes events, supplies
    the endpoint properties and applies the returned changes. This layer keeps
    no service handles or session pointers.

--*/

#pragma once

#include <windows.h>
#include <list>

namespace PhoneAudio
{
enum class CategoryTable : unsigned
{
    Phone = 21,
    DesktopWithSpeech = 24
};

struct VolumeChange
{
    bool RecalculateRender = false;
    bool Persist = false;
    bool SetEndpoint = false;
    bool SetTelephony = false;
    float Master = 0;
};

//
// Update only the group gain. The audio service also consumes both
// mute flags, the class gain and the time.
//
struct StreamCategoryPolicyVolumes
{
    BYTE ClassMute;
    float ClassGain;
    BYTE GroupMute;
    float GroupGain;
    LONGLONG Time;
};

static_assert(offsetof(StreamCategoryPolicyVolumes, ClassGain) == 4 &&
              offsetof(StreamCategoryPolicyVolumes, GroupMute) == 8 &&
              offsetof(StreamCategoryPolicyVolumes, GroupGain) == 12 &&
              offsetof(StreamCategoryPolicyVolumes, Time) == 16 && sizeof(StreamCategoryPolicyVolumes) == 24,
              "ARM64 policy result layout");

struct VolumeGroup
{
    float Gain;          // +88, committed
    float Share;         // +92, relative to the endpoint
    bool Muted;          // +96
    float Requested;     // +100, may change again before the queued work runs
    DWORD ActiveStreams; // +184, includes the last stream during its grace period
    ULONGLONG Expires;
};

constexpr size_t ContextBytes = 4096;
constexpr size_t GroupCount = 3;

class CEndpointVolumeContext
{
public:
    //
    // The returned pointers remain valid until this endpoint goes away.
    //
    PCWSTR Id() const
    {
        return m_id;
    }

    float Master() const
    {
        return m_master;
    }

    const VolumeGroup *FindGroup(PCWSTR group) const;
    float GetPolicyVolume(unsigned category, unsigned dataFlow) const;

    HRESULT UpdateLastRequestedVolumeGroupVolume(PCWSTR group, float gain);
    HRESULT VolumeGroupVolumeChanged(PCWSTR group, VolumeChange& change);
    HRESULT VolumeGroupMuteChanged(PCWSTR group, bool mute, VolumeChange& change);
    HRESULT OnEndpointVolumeChanged(REFGUID context, float gain, bool mute, VolumeChange& change);
    HRESULT OnCellularCallStateChanged(bool starting);
    HRESULT HandleStreamStateChanged(unsigned category, unsigned dataFlow, bool starting, ULONGLONG nowMs);
    bool OnEPCtxVolumeReevalGracePeriodExpired(ULONGLONG nowMs);

    //
    // PKEY_EndpointVolumeGroupVolume. Load once on creation, before accepting requests.
    // A missing property is (nullptr, 0). Supply the observed hardware gain and mute in either case.
    //
    HRESULT LoadPersistedVolumeContextForEndpoint(const BYTE *buffer, size_t size, float currentGain,
                                                  bool currentMute, VolumeChange& change);
    HRESULT SerializeVolumeGroups(BYTE *buffer, size_t capacity, size_t& used) const;
    HRESULT DeserializeVolumeGroups(const BYTE *buffer, size_t size);

private:
    friend class CVolumeManager;
    friend class VolumeHost;

    size_t FindIndex(PCWSTR group) const;
    bool StreamAppliesToVolumeGroup(size_t index, unsigned category, unsigned dataFlow) const;
    void ReevaluateEndpointAndTelephonyVolume(VolumeChange& change);
    void UpdateShares();
    size_t DisplayGroup() const;

    WCHAR m_id[56] = {};
    WCHAR m_name[64] = {};
    CategoryTable m_categories = CategoryTable::Phone;
    size_t m_count = 0;
    VolumeGroup m_groups[GroupCount] = {};
    float m_master = 0;
    DWORD m_calls = 0;
};

class CVolumeManager
{
public:
    explicit CVolumeManager(CategoryTable categories) :
        m_categories(categories)
    {
    }

    HRESULT AddEndpoint(PCWSTR id, PCWSTR name, const GUID *containerId);
    HRESULT RemoveEndpoint(PCWSTR id);
    CEndpointVolumeContext *FindEndpoint(PCWSTR id);
    const CEndpointVolumeContext *FindEndpoint(PCWSTR id) const;
    void ApplyPolicyVolume(PCWSTR id, unsigned category, unsigned dataFlow,
                           StreamCategoryPolicyVolumes& volumes) const;

    //
    // WNF contextual volume state. Only S_OK produces a packet to publish.
    //
    HRESULT SerializeEVC(PCWSTR defaultId, BYTE (&packet)[ContextBytes]) const;

private:
    friend class VolumeSessions;
    friend class VolumeHost;

    void ClearStreamActivity();

    CategoryTable m_categories;
    std::list<CEndpointVolumeContext> m_endpoints;
};
}
