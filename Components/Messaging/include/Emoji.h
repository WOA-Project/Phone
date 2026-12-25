/*++

Module Name:

    Emoji.h

Abstract:

    The emoji of the picker.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace Microsoft::Apps::Messaging
{
struct EmojiGroup
{
    wchar_t const *name; // text id
    wchar_t const *icon;
    bool ascii;
    std::vector<wchar_t const *> emoji;
};

std::vector<EmojiGroup> const &
EmojiGroups();
} // namespace Microsoft::Apps::Messaging
