/*++

Module Name:

    VolumeHost.h

Abstract:

    Volume group work queue owned by a single policy manager. Session and stream
    arguments must be the free-threaded service interfaces. The owner retains
    its desktop callbacks and starts the queue before accepting client sessions.

--*/

#pragma once

#include "VolumeBackend.h"
#include "VolumeBridge.h"

namespace PhoneAudio
{
class VolumeHost final : public VolumeDeviceEvents
{
public:
    using Clock = ULONGLONG (*)();

    explicit VolumeHost(CategoryTable categories, Clock clock = nullptr);
    ~VolumeHost();

    VolumeHost(const VolumeHost&) = delete;
    VolumeHost& operator=(const VolumeHost&) = delete;

    //
    // The owner starts the queue once. Start accepts events without
    // waiting for MMDevice. Flush reports the first queued error since
    // the previous Flush. Never flush or stop from a callback or while
    // holding a service lock.
    //
    HRESULT Start(VolumeBackend& backend);
    HRESULT Flush();
    void Stop();

    //
    // Preserve native results. Only the known empty operations accept group requests.
    //
    HRESULT CompleteSupport(HRESULT desktop, BOOL& supported) const;
    HRESULT CompletePolicy(HRESULT desktop, IAudioStreamPolicyVolumeClient *client,
                           StreamCategoryPolicyVolumes& volumes) const;
    HRESULT NotifyVolumeGroupVolumeChange(HRESULT desktop, PCWSTR id, PCWSTR group, float gain);
    HRESULT NotifyVolumeGroupMuteChange(HRESULT desktop, PCWSTR id, PCWSTR group, bool mute);
    HRESULT OnCellularCallStateChanged(HRESULT desktop, unsigned flow, PCWSTR id, int state);

    HRESULT OnStreamStateChanged(IAudioSessionInfo *session, int oldState, int newState, IAudioStreamInfo *stream);
    HRESULT OnStreamDestroy(IAudioSessionInfo *session, IAudioStreamInfo *stream);
    HRESULT OnSessionDisconnected(IAudioSessionInfo *session);

    void DevicesChanged() noexcept override;
    void VolumeChanged(PCWSTR id, REFGUID context, float gain, bool mute) noexcept override;

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
