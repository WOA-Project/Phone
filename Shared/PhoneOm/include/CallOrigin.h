/*++

Module Name:

    CallOrigin.h

Abstract:

    Where the answer of the caller ID app goes in PH_CALL_INFO of 19564.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "LineAdapterChannel.h"

/*++

Routine Description:

    What the caller ID app said about a call. The service of 19564 put it into the call; a contact
    comes before the name and the picture of the app.

--*/

inline void
MergeOrigin(const ChannelReply &reply,
            BYTE *call)
{
    static const struct
    {
        DWORD Part;
        size_t Offset, Size;
        bool OnlyEmpty;
    } parts[] = {{OriginCategory, 4556, 80, false},
                 {OriginDescription, 4716, 128, false},
                 {OriginLocation, 4356, 100, false},
                 {OriginName, 0, 80, true},
                 {OriginPicture, 1392, 260, true}};
    const WCHAR *text = reply.Text;
    for (const auto &part : parts)
    {
        const WCHAR *end = wcschr(text, channelSeparator);
        const size_t length = end ? end - text : wcslen(text);
        WCHAR *target = reinterpret_cast<WCHAR *>(call + part.Offset);
        if ((reply.A & part.Part) && length < part.Size && (!part.OnlyEmpty || !*target))
        {
            memcpy(target, text, length * sizeof(WCHAR));
            target[length] = 0;
        }
        text += end ? length + 1 : length;
    }
}
