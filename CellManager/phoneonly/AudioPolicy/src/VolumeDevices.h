/*++

Module Name:

    VolumeDevices.h

Abstract:

    Render devices, volume subscriptions and the default console endpoint. One
    COM worker handles the snapshots requested at startup and after device
    notifications.

--*/

#pragma once

#include <windows.h>
#include <memory>
#include <string>
#include <vector>

struct IMMDeviceEnumerator;

namespace PhoneAudio
{
struct VolumeDevice
{
    std::wstring Id;
    std::wstring Name;
    GUID ContainerId = {};   // Only a VT_CLSID can identify an internal endpoint.
    std::vector<BYTE> Saved; // Empty means there was no VT_BLOB.
    float Gain = 0;
    bool Muted = false;
};

struct VolumeDeviceEvents
{
    //
    // Called on audio callback threads. Copy the arguments into the queue
    // and return without waiting for the worker. Never call back into
    // MMDevice or VolumeDevices from here.
    //
    virtual void DevicesChanged() noexcept = 0;
    virtual void VolumeChanged(PCWSTR id, REFGUID context, float gain, bool mute) noexcept = 0;
    virtual ~VolumeDeviceEvents() = default;
};

class VolumeDevices
{
public:
    VolumeDevices();
    ~VolumeDevices();

    VolumeDevices(const VolumeDevices&) = delete;
    VolumeDevices& operator=(const VolumeDevices&) = delete;

    HRESULT Start(VolumeDeviceEvents& events);
    HRESULT Start(VolumeDeviceEvents& events, IMMDeviceEnumerator *enumerator);

    //
    // Keep events alive through Stop. Call this outside any lock used to enqueue events.
    //
    void Stop();

    //
    // A failed snapshot preserves both outputs and the previous subscriptions.
    //
    HRESULT Snapshot(std::vector<VolumeDevice>& devices, std::wstring& defaultId);

    HRESULT SetMaster(PCWSTR id, float gain);
    HRESULT Persist(PCWSTR id, const BYTE *data, size_t size);

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
