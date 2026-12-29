/*++

Module Name:

    AudioInterfaces.h

Abstract:

    Interfaces between the audio service and its policy manager, as far as the volume groups need them. Windows has no
    headers for them. The slots were compared with the symbols of 18362 to 29728.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#pragma once
#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <unknwn.h>

//
// Calls the method in a slot of an object whose interface changes with the build.
//
template <class Result, class... Arguments>
Result CallSlot(IUnknown *object, ULONG slot, Arguments... arguments)
{
    using Method = Result(STDMETHODCALLTYPE *)(IUnknown *, Arguments...);
    return reinterpret_cast<Method>((*reinterpret_cast<void ***>(object))[slot])(object, arguments...);
}

//
// The volume of one endpoint, CVolumeStrip
//
namespace VolumeStrip
{
constexpr ULONG SetLevel = 8;             // see SetStripVolume
constexpr ULONG GetLevel = 10;            // (float *)
constexpr ULONG GetMute = 19;             // (BOOL *)
constexpr ULONG AddNotification = 29;     // (IAudioEndpointVolumeCallback *)
constexpr ULONG DeleteNotification = 30;  // (IAudioEndpointVolumeCallback *)
}

inline HRESULT SetStripVolume(IUnknown *strip, const GUID& context, float volume)
{
    return CallSlot<HRESULT>(strip, VolumeStrip::SetLevel, &context, 0ul, volume);
}

namespace AudioProcess
{
constexpr ULONG IsBackgroundAudioCapable = 17; // BOOL
constexpr ULONG IsBackgroundAudioTask = 34;    // BOOL
}

namespace AudioSession
{
constexpr ULONG GetState = 4;      // AudioSessionState
constexpr ULONG GetEndpointId = 9; // PCWSTR
}

namespace AudioStream
{
constexpr ULONG GetProcess = 3;      // (IAudioProcess **)
constexpr ULONG GetCategory = 6;     // ULONG
constexpr ULONG IsCaptureStream = 8; // BOOL
}

namespace StreamVolumeClient
{
constexpr ULONG GetProcess = 3;    // (IAudioProcess **)
constexpr ULONG GetEndpointId = 5; // PCWSTR
constexpr ULONG GetCategory = 7;   // ULONG
constexpr ULONG GetDataFlow = 9;   // EDataFlow
}

namespace TelephonyControl
{
constexpr ULONG SetVolume = 15; // (float)
}

struct StreamCategoryPolicyVolumes
{
    BOOLEAN Silenced;
    float StreamClassShare;
    BOOLEAN VolumeGroupOff;
    float VolumeGroupShare; // Windows writes 1.0, but the audio service still multiplies it into the volume of the stream
    LONGLONG RampTime;
};
static_assert(FIELD_OFFSET(StreamCategoryPolicyVolumes, VolumeGroupShare) == 12, "layout of the audio service");
static_assert(sizeof(StreamCategoryPolicyVolumes) == 24, "layout of the audio service");

enum AudioStreamState : ULONG
{
    AudioStreamInactive,
    AudioStreamActive,
};
