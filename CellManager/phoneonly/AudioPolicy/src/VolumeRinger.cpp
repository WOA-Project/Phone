/*++

Module Name:

    VolumeRinger.cpp

Abstract:

    Updates the shared ringer and vibrate setting in Phone 18362 and 19041. See
    research/notes/VOLUMERINGER.md for the two update paths.

--*/

#include "VolumeRinger.h"

namespace PhoneAudio
{
HRESULT VolumeRinger::LoadAudioSettings(const PROPVARIANT& value)
{
    return value.vt == VT_UI4 ? SetRingerVibrateState(value.ulVal) : S_OK;
}

HRESULT VolumeRinger::SetRingerVibrateState(DWORD state)
{
    //
    // Apply the phone's persisted-value check to requests entering this boundary as well.
    //
    if (state > (Ringer | Vibrate))
    {
        return E_INVALIDARG;
    }

    if (m_state == state)
    {
        return S_OK;
    }

    PROPVARIANT value = {};
    value.vt = VT_UI4;
    value.ulVal = state;

    HRESULT result = m_output.SetAudioConfig(RingerStateProperty, value, false);

    if (FAILED(result))
    {
        return result;
    }

    m_state = state;

    //
    // Listeners may read the new state immediately. A publication failure does not undo the
    // setting.
    //
    m_output.PublishStateData(RingerChangedStateName, &state, sizeof(state));

    return S_OK;
}

HRESULT CompleteSetRingerVibrateState(HRESULT desktop, DWORD state, VolumeRinger *verifiedFallback)
{
    if (!verifiedFallback || desktop != E_NOTIMPL)
    {
        return desktop;
    }

    return verifiedFallback->SetRingerVibrateState(state);
}

DWORD CompleteGetRingerVibrateState(DWORD desktop, const VolumeRinger *verifiedFallback)
{
    if (!verifiedFallback || desktop != 0)
    {
        return desktop;
    }

    return verifiedFallback->GetRingerVibrateState();
}
}
