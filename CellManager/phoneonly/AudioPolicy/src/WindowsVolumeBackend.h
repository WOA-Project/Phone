/*++

Module Name:

    WindowsVolumeBackend.h

Abstract:

    The MMDevice and contextual volume state calls used by VolumeHost. The owner supplies
    the cellular volume writer so that only one component controls the call volume.

--*/

#pragma once

#include "VolumeBackend.h"

namespace PhoneAudio
{
struct VolumeTelephony
{
    virtual HRESULT SetTelephony(PCWSTR id, float gain) = 0;
    virtual ~VolumeTelephony() = default;
};

struct VolumeWnfApi
{
    using PublishFunction = LONG(NTAPI *)(UINT64 state, const GUID *type, const void *data, ULONG size,
                                          const void *scope);
    using QueryFunction = LONG(NTAPI *)(const UINT64 *state, const GUID *type, const void *scope,
                                        ULONG *change, void *data, ULONG *size);

    PublishFunction Publish = nullptr;
    QueryFunction Query = nullptr;
};

class WindowsVolumeBackend final : public VolumeBackend
{
public:
    //
    // Keep the supplied interfaces alive through Stop. The second constructor uses only the
    // supplied APIs.
    //
    explicit WindowsVolumeBackend(VolumeTelephony& telephony);
    WindowsVolumeBackend(VolumeTelephony& telephony, VolumeWnfApi api, IMMDeviceEnumerator& enumerator);

    HRESULT Start(VolumeDeviceEvents& events) override;
    void Stop() override;
    HRESULT Snapshot(std::vector<VolumeDevice>& devices, std::wstring& defaultId) override;
    HRESULT SetMaster(PCWSTR id, float gain) override;
    HRESULT Persist(PCWSTR id, const BYTE *data, size_t size) override;
    HRESULT SetTelephony(PCWSTR id, float gain) override;
    HRESULT Publish(const BYTE (&packet)[ContextBytes]) override;
    HRESULT Read(BYTE (&packet)[ContextBytes]) override;

private:
    VolumeTelephony& m_telephony;
    VolumeWnfApi m_api;
    IMMDeviceEnumerator *m_enumerator = nullptr;
    VolumeDevices m_devices;
    bool m_started = false;
};
}
