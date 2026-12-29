/*++

Module Name:

    DialMedia.h

Abstract:

    Select the existing call buttons and the media requested by the caller.
    The dial pad and a return call have different entry points in CallsPresenters.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

namespace CallsApp
{

enum class DialButtons
{
    Audio = 0,
    Split = 1,
    RealTimeText = 2
};

inline DialButtons
SelectDialButtons(bool enabled,
                  bool automatic)
{
    if (!enabled)
    {
        return DialButtons::Audio;
    }

    return automatic ? DialButtons::RealTimeText : DialButtons::Split;
}

//
// The history presenter also checks the automatic setting when the
// previous call was a video call.
//
enum class DialMedia
{
    Audio = 0,
    AudioAndVideo = 1,
    AudioAndRealTimeText = 2
};

inline DialMedia
SelectDialMedia(bool video,
                bool realTimeText)
{
    if (realTimeText)
    {
        return DialMedia::AudioAndRealTimeText;
    }

    return video ? DialMedia::AudioAndVideo : DialMedia::Audio;
}

} // namespace CallsApp
