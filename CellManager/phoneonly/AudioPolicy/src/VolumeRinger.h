/*++

Module Name:

    VolumeRinger.h

Abstract:

    The shared ringer and vibration setting of AudioSrvPolicyManager.
    The owner serializes changes and supplies the output for the lifetime
    of the policy.

--*/

#pragma once

#include <windows.h>
#include <propidl.h>

namespace PhoneAudio
{
constexpr PROPERTYKEY RingerStateProperty = {
    {0x6c2c9083, 0x2db1, 0x4ef5, {0x85, 0x14, 0x81, 0xa0, 0xbc, 0xe4, 0x96, 0xaf}}, 2};
constexpr ULONGLONG RingerChangedStateName = 0x02821B2CA3BC4875ULL;

struct RingerOutput
{
    virtual ~RingerOutput() = default;
    virtual HRESULT SetAudioConfig(const PROPERTYKEY& key, const PROPVARIANT& value, bool flag) = 0;
    virtual DWORD PublishStateData(ULONGLONG stateName, const void *data, DWORD size) = 0;
};

class VolumeRinger
{
public:
    static constexpr DWORD Ringer = 2;
    static constexpr DWORD Vibrate = 1;

    explicit VolumeRinger(RingerOutput& output) :
        m_output(output)
    {
    }

    VolumeRinger(const VolumeRinger&) = delete;
    VolumeRinger& operator=(const VolumeRinger&) = delete;

    //
    // Load only RingerStateProperty. Use VT_EMPTY for a missing setting.
    //
    HRESULT LoadAudioSettings(const PROPVARIANT& value);
    HRESULT SetRingerVibrateState(DWORD state);

    DWORD GetRingerVibrateState() const { return m_state; }

private:
    RingerOutput& m_output;
    DWORD m_state = Ringer | Vibrate;
};

//
// Pass nullptr unless both desktop methods and their slots are verified stubs. The getter alone
// cannot distinguish a desktop stub from a real silent state.
//
HRESULT CompleteSetRingerVibrateState(HRESULT desktop, DWORD state, VolumeRinger *verifiedFallback);
DWORD CompleteGetRingerVibrateState(DWORD desktop, const VolumeRinger *verifiedFallback);
}
