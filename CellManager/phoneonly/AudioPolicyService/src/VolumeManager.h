/*++

Module Name:

    VolumeManager.h

Abstract:

    The volume groups of a phone: media, ringer and calls have a volume each, for every endpoint. The endpoint itself is set
    to the loudest of them, and the streams of the others get their share of it.

    This is CVolumeManager of the policy manager that phones had (onecorepolicymanager\volumemanager.cpp, Phone 18362),
    without what Windows still does itself: the volumes of stream classes and ducking.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#pragma once
#include "AudioInterfaces.h"
#include "SerialWorkQueue.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

constexpr ULONG AudioCategoryCount = 21;
constexpr ULONG AudioApplicationTypeCount = 2; // "none" and "backgroundaudio"

//
// Who changed a volume
//
extern const GUID VolumeChangedByGroups;   // the endpoint, because of a group
extern const GUID VolumeChangedByEndpoint; // the group, because of the endpoint

//
// The volumes of the groups, in the properties of the endpoint
//
extern const PROPERTYKEY EndpointVolumeGroupVolumeKey;

//
// What the volume manager needs from the policy manager and the audio service
//
struct VolumeSystem
{
    virtual HKEY MachineKey() = 0; // HKEY_LOCAL_MACHINE
    virtual IMMDeviceEnumerator *Enumerator() = 0;
    virtual HRESULT GetVolumeStrip(PCWSTR endpoint, IUnknown **strip) = 0; // see VolumeStrip
    virtual bool IsCellularCallActive(PCWSTR endpoint) = 0;
    virtual HRESULT SetCellularVolume(float volume) = 0;
    virtual void PublishVolumeContext(const void *data, ULONG size) = 0;

    //
    // These two return at once, the volume manager hears of the change later.
    //
    virtual HRESULT NotifyVolumeGroupVolumeChange(PCWSTR endpoint, PCWSTR group, const GUID& context, float volume) = 0;
    virtual HRESULT NotifyVolumeGroupMuteChange(PCWSTR endpoint, PCWSTR group, bool mute) = 0;

    //
    // Calls GracePeriodExpired
    //
    virtual HRESULT BeginGracePeriod(PCWSTR endpoint, PCWSTR group, DWORD milliseconds,
                                     std::unique_ptr<SerialWorkQueue::Timer>& timer) = 0;

protected:
    ~VolumeSystem() = default;
};

struct BalanceGroup;

//
// Which streams a group is for
//
struct StreamFilter
{
    bool Categories[AudioCategoryCount] = {};
    bool ApplicationTypes[AudioApplicationTypeCount] = {true, true};

    bool Includes(IUnknown *process, EDataFlow flow, ULONG category) const; // see AudioProcess
};

struct VolumeGroup
{
    std::wstring Name;
    std::wstring FriendlyName;
    StreamFilter Streams;
    float Volume = 1.0f;
    float Share = 1.0f; // of the volume of the endpoint
    bool Mute = false;
    float LastRequestedVolume = 1.0f; // guarded by Section
    CRITICAL_SECTION Section;
    WORD Steps = 10;
    WORD GlyphMuted = 0;
    WORD GlyphUnmuted = 0;
    WORD GlyphMutedVibrateOff = 0;
    WORD GlyphMutedVibrateOn = 0;
    bool DefaultDisplay = false;
    bool DisplayOnlyWhenActive = false;
    bool ExclusiveDisplayWhenActive = false;
    bool IsLinkedToSystemRingerToggle = false;
    bool IsDefaultMediaVolumeGroup = false;
    bool ControlsCellularVolume = false;
    ULONG DefaultVolumeStep = 10;
    std::weak_ptr<BalanceGroup> Balance;
    ULONG ActiveStreams = 0;
    ULONG Priority = 0xFFFF;
    bool UniquePerEndpoint = false;
    bool Displayed = false;
    bool InGracePeriod = false;
    std::unique_ptr<SerialWorkQueue::Timer> GracePeriod;

    VolumeGroup();
    VolumeGroup(const VolumeGroup& other); // the settings, not the streams
    VolumeGroup& operator=(const VolumeGroup&) = delete;
    ~VolumeGroup();

    void SetLastRequestedVolume(float volume);
};

struct BalanceGroup
{
    std::wstring Name;
    std::shared_ptr<VolumeGroup> Primary;
    std::shared_ptr<VolumeGroup> Secondary;
    float Balance = 1.0f; // -1: only the primary group, 1: only the secondary one
};

using VolumeGroups = std::unordered_map<std::wstring, std::shared_ptr<VolumeGroup>>;

class EndpointVolumeContext
{
    class Listener;

    VolumeSystem& m_system;
    std::wstring m_endpoint;
    Listener *m_listener = nullptr;
    mutable CRITICAL_SECTION m_section; // against notifications of the endpoint while it gets its groups

    HRESULT OnEndpointVolumeChanged(const AUDIO_VOLUME_NOTIFICATION_DATA& data);

public:
    VolumeGroups Groups;
    float Volume = 1.0f; // of the endpoint, as set last
    std::wstring FriendlyName;

    explicit EndpointVolumeContext(VolumeSystem& system);
    EndpointVolumeContext(const EndpointVolumeContext&) = delete;
    EndpointVolumeContext& operator=(const EndpointVolumeContext&) = delete;
    ~EndpointVolumeContext();

    HRESULT Initialize(PCWSTR endpoint);
    void SetGroups(VolumeGroups groups);
    std::shared_ptr<VolumeGroup> FindGroup(PCWSTR name) const;
};

//
// Unless noted, everything runs on the queue of the policy manager.
//
class VolumeManager
{
    struct StreamVolume
    {
        StreamFilter Streams;
        float Share;
    };
    using StreamVolumes = std::unordered_map<std::wstring, std::vector<StreamVolume>>; // for each endpoint

    VolumeSystem& m_system;
    VolumeGroups m_groups;
    std::vector<std::shared_ptr<BalanceGroup>> m_balanceGroups;
    std::unordered_map<std::wstring, std::unique_ptr<EndpointVolumeContext>> m_endpoints;
    SRWLOCK m_endpointsLock = SRWLOCK_INIT; // only for UpdateLastRequestedVolumeGroupVolume
    std::wstring m_defaultEndpoint;
    bool m_hasDefaultEndpoint = false;

    //
    // What GetVolumeGroupShare needs, replaced as a whole. The phone took its lock there, while the same lock is held to set
    // the volume of the endpoint. This way the audio service never waits for a change of a volume.
    //
    std::shared_ptr<const StreamVolumes> m_streamVolumes;
    SRWLOCK m_streamVolumesLock = SRWLOCK_INIT;

    HRESULT InitializePolicyTable();
    HRESULT ReadVolumeGroup(HKEY parent, PCWSTR name);
    std::shared_ptr<BalanceGroup> GetBalanceGroup(const std::wstring& name);

    EndpointVolumeContext *FindEndpoint(PCWSTR endpoint);
    bool DoesVolumeGroupApplyToEndpoint(const std::wstring& group, IMMDevice *device);
    HRESULT AddEndpoint(PCWSTR endpoint, IMMDevice *device);
    HRESULT CreateVolumeContextForEndpoint(EndpointVolumeContext& context, PCWSTR endpoint, IMMDevice *device);

    HRESULT ReevaluateEndpointAndTelephonyVolume(PCWSTR endpoint, EndpointVolumeContext& context);
    HRESULT UpdateVolumeForVolumeGroup(PCWSTR endpoint, PCWSTR group, bool& changed, const GUID& changedBy);
    HRESULT UpdateMuteForVolumeGroup(PCWSTR endpoint, PCWSTR group, bool mute, bool& changed);
    HRESULT RestoreVolumeGroup(PCWSTR endpoint, PCWSTR group, float volume, bool mute);
    void SetBalance(const BalanceGroup& balance);

    HRESULT LoadGlobalVolumeGroupSettings();
    HRESULT PersistGlobalVolumeGroupSettings();
    HRESULT PersistPerEndpointVolumeGroupSettings(PCWSTR endpoint);
    static std::vector<BYTE> SerializeVolumeGroups(const VolumeGroups& groups);
    HRESULT DeserializeVolumeGroups(const BYTE *data, ULONG size, PCWSTR endpoint);

    void UpdateStreamVolumes();
    HRESULT SerializePublishVolumeContext();

public:
    explicit VolumeManager(VolumeSystem& system);
    ~VolumeManager();
    VolumeManager(const VolumeManager&) = delete;
    VolumeManager& operator=(const VolumeManager&) = delete;

    HRESULT Initialize();
    HRESULT CreateEndpointContexts();

    //
    // On any thread, before the change itself is queued. Of several changes in the queue, the first already applies the last.
    //
    void UpdateLastRequestedVolumeGroupVolume(PCWSTR endpoint, PCWSTR group, float volume);

    //
    // Without an endpoint: groups that have one volume for all of them
    //
    HRESULT VolumeGroupVolumeChanged(PCWSTR endpoint, PCWSTR group, bool& changed, const GUID& changedBy);
    HRESULT VolumeGroupMuteChanged(PCWSTR endpoint, PCWSTR group, bool mute, bool& changed);
    HRESULT UpdateBalanceForBalanceGroup(PCWSTR name, float balance);

    void HandleStreamStateChanged(IUnknown *process, PCWSTR endpoint, ULONG category, EDataFlow flow, AudioStreamState state);
    void GracePeriodExpired(PCWSTR endpoint, PCWSTR group);
    void HandleDefaultRenderDeviceChanged(PCWSTR endpoint);
    HRESULT HandleRenderEndpointStateChanged(PCWSTR endpoint, bool active);

    float GetVolumeGroupShare(IUnknown *client); // on any thread, see StreamVolumeClient
};
