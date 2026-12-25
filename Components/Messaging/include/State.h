/*++

Module Name:

    State.h

Abstract:

    What the app and the tasks of its package share: the settings and the lines.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Chat.h"

namespace Microsoft::Apps::Messaging
{
//
// The lines are read when the program starts and whenever they change.
//
std::vector<Line> &
CurrentLines();
Line const *
FindLine(std::wstring const &id);

Object ^
Setting(wchar_t const *name);
void
SetSetting(wchar_t const *name,
           Object ^value);
bool
IsSet(wchar_t const *name,
      bool otherwise);
} // namespace Microsoft::Apps::Messaging
