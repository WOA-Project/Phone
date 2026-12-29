/*++

Module Name:

    VoicemailCount.h

Abstract:

    Compute the message count published by the phone's voicemail helper.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <vector>

namespace CallsApp
{

template <typename LineType>
unsigned
CountVoicemailMessages(std::vector<LineType> const &lines,
                       LineType const *outgoing,
                       bool linked)
{
    unsigned count = 0;
    unsigned cellular = 0;

    if (linked)
    {
        for (auto const &line : lines)
        {
            if (line.cellular)
            {
                ++cellular;
            }
        }
    }

    if (cellular > 1)
    {
        //
        // An unknown count on any linked SIM replaces the whole total.
        // The helper checks every line before it applies the display limit.
        //
        for (auto const &line : lines)
        {
            if (!line.cellular)
            {
                continue;
            }

            if (line.voicemailCount == -1)
            {
                return 1;
            }

            count += static_cast<unsigned>(line.voicemailCount);
        }
    }
    else if (outgoing)
    {
        if (outgoing->voicemailCount == -1)
        {
            return 1;
        }

        count = static_cast<unsigned>(outgoing->voicemailCount);
    }

    return count > 99 ? 99 : count;
}

} // namespace CallsApp
