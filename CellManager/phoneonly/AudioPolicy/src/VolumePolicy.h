/*++

Module Name:

    VolumePolicy.h

Abstract:

    The Phone 18362 Audio\Policy\VolumeGroups settings in the order used here for
    serialization. The original implementation used an unordered map. Friendly names come
    from strings 5824 through 5826 in both supplied en-US extension MUIs.

--*/

#pragma once

#include "VolumeManager.h"

namespace PhoneAudio
{
struct GroupPolicy
{
    PCWSTR Id;
    PCWSTR FriendlyName;
    DWORD Categories;
    DWORD Priority;
    WORD Steps;
    WORD DefaultStep;
    WORD MutedGlyph;
    WORD UnmutedGlyph;
    bool DefaultDisplay;
    bool DisplayOnlyWhenActive;
    bool ExclusiveDisplayWhenActive;
    bool LinkedToRinger;
    bool DefaultMedia;
    bool ControlsCellularVolume;
};

//
// The policy manager uses its own stream category numbers.
//
constexpr DWORD SystemCategories =
    (1u << 4) | (1u << 5) | (1u << 12) | (1u << 13) | (1u << 14) | (1u << 16) | (1u << 17) | (1u << 19);
constexpr DWORD CallCategories = (1u << 3) | (1u << 15);
constexpr DWORD MediaCategories = ~(SystemCategories | CallCategories);

constexpr WORD MutedVibrateOff = 0xE7ED;
constexpr WORD MutedVibrateOn = 0xE877;

constexpr GroupPolicy Groups[] = {
    {L"UVCVolumeType_MediaPlusVolume", L"Media + Apps", MediaCategories, 2, 30, 20, 0xE74F, 0xE995,
     false, false, false, false, true, false},
    {L"UVCVolumeType_SystemVolume", L"Ringer + Notifications", SystemCategories, 3, 10, 10, 0xE74F, 0xEA8F,
     true, false, false, true, false, false},
    {L"UVCVolumeType_PhoneCallVolume", L"In-call", CallCategories, 1, 10, 10, 0xE717, 0xE717,
     false, true, true, false, false, true},
};

static_assert(ARRAYSIZE(Groups) == GroupCount, "Group table size");

inline bool ValidGain(float gain)
{
    return gain >= 0.0f && gain <= 1.0f;
}
}
