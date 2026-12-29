/*++

Module Name:

    VolumeBackend.h

Abstract:

    Device operations and contextual volume packets used by the volume host. The
    owner supplies the backend and keeps it alive until the host stops.

--*/

#pragma once

#include "VolumeDevices.h"
#include "VolumeManager.h"

namespace PhoneAudio
{
//
// The host calls every method on its MTA worker thread.
//
struct VolumeBackend
{
    virtual HRESULT Start(VolumeDeviceEvents& events) = 0;
    virtual void Stop() = 0;

    virtual HRESULT Snapshot(std::vector<VolumeDevice>& devices, std::wstring& defaultId) = 0;
    virtual HRESULT SetMaster(PCWSTR id, float gain) = 0;
    virtual HRESULT Persist(PCWSTR id, const BYTE *data, size_t size) = 0;
    virtual HRESULT SetTelephony(PCWSTR id, float gain) = 0;

    virtual HRESULT Publish(const BYTE (&packet)[ContextBytes]) = 0;

    //
    // S_OK only for a complete read of ContextBytes bytes.
    //
    virtual HRESULT Read(BYTE (&packet)[ContextBytes]) = 0;

    virtual ~VolumeBackend() = default;
};
}
