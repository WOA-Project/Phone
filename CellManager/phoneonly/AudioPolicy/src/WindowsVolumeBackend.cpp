/*++

Module Name:

    WindowsVolumeBackend.cpp

Abstract:

    CVolumeManager::SerializePublishEVC publishes the complete 4096-byte buffer that
    AudioSes reads. A separate buffer protects the previous copy when a query fails.

--*/

#include "WindowsVolumeBackend.h"
#include "VolumePolicy.h"

namespace PhoneAudio
{
namespace
{
constexpr UINT64 ContextState = 0x02821B2CA3BC3875ULL;

template <typename Function>
Function NtFunction(HMODULE module, PCSTR name)
{
    return reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(module, name)));
}

VolumeWnfApi ResolveWnf()
{
    const HMODULE module = GetModuleHandleW(L"ntdll.dll");
    if (!module)
    {
        return {};
    }

    return {NtFunction<VolumeWnfApi::PublishFunction>(module, "RtlPublishWnfStateData"),
            NtFunction<VolumeWnfApi::QueryFunction>(module, "NtQueryWnfStateData")};
}

//
// An informational status does not establish that the synchronous operation completed.
//
HRESULT ExactResult(HRESULT result)
{
    return result > 0 ? E_UNEXPECTED : result;
}

HRESULT NativeResult(LONG status)
{
    return status < 0 ? HRESULT_FROM_NT(status) : ExactResult(status);
}
}

WindowsVolumeBackend::WindowsVolumeBackend(VolumeTelephony& telephony) :
    m_telephony(telephony),
    m_api(ResolveWnf())
{
}

WindowsVolumeBackend::WindowsVolumeBackend(VolumeTelephony& telephony, VolumeWnfApi api,
                                           IMMDeviceEnumerator& enumerator) :
    m_telephony(telephony),
    m_api(api),
    m_enumerator(&enumerator)
{
}

HRESULT WindowsVolumeBackend::Start(VolumeDeviceEvents& events)
{
    if (m_started)
    {
        return E_UNEXPECTED;
    }

    if (!m_api.Publish || !m_api.Query)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    const HRESULT result = m_enumerator ? m_devices.Start(events, m_enumerator) : m_devices.Start(events);
    m_started = result == S_OK;
    return ExactResult(result);
}

void WindowsVolumeBackend::Stop()
{
    m_started = false;
    m_devices.Stop();
}

HRESULT WindowsVolumeBackend::Snapshot(std::vector<VolumeDevice>& devices, std::wstring& defaultId)
{
    return ExactResult(m_devices.Snapshot(devices, defaultId));
}

HRESULT WindowsVolumeBackend::SetMaster(PCWSTR id, float gain)
{
    return ExactResult(m_devices.SetMaster(id, gain));
}

HRESULT WindowsVolumeBackend::Persist(PCWSTR id, const BYTE *data, size_t size)
{
    return ExactResult(m_devices.Persist(id, data, size));
}

HRESULT WindowsVolumeBackend::SetTelephony(PCWSTR id, float gain)
{
    if (!m_started)
    {
        return E_UNEXPECTED;
    }

    if (!id || !*id || wcsnlen(id, 56) == 56 || !ValidGain(gain))
    {
        return E_INVALIDARG;
    }

    return ExactResult(m_telephony.SetTelephony(id, gain));
}

HRESULT WindowsVolumeBackend::Publish(const BYTE (&packet)[ContextBytes])
{
    if (!m_started)
    {
        return E_UNEXPECTED;
    }

    return NativeResult(m_api.Publish(ContextState, nullptr, packet,
                                      static_cast<ULONG>(sizeof(packet)), nullptr));
}

HRESULT WindowsVolumeBackend::Read(BYTE (&packet)[ContextBytes])
{
    if (!m_started)
    {
        return E_UNEXPECTED;
    }

    ULONG change = 0;
    BYTE next[ContextBytes] = {};
    ULONG size = static_cast<ULONG>(sizeof(next));

    const HRESULT result = NativeResult(m_api.Query(&ContextState, nullptr, nullptr, &change, next, &size));
    if (result != S_OK)
    {
        return result;
    }

    if (size != sizeof(next))
    {
        return HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
    }

    memcpy(packet, next, sizeof(next));

    return S_OK;
}
}
