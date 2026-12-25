/*++

Module Name:

    Notifications.h

Abstract:

    Notifications of messages and the badge of the tile.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Chat.h"

namespace Microsoft::Apps::Messaging
{
//
// The conversation that the user is looking at. It needs no notifications.
//
void
SetWatched(std::wstring const &conversation);
bool
IsWatched(std::wstring const &conversation);

Task<void>
ShowMessage(Message message);
void
ShowNotice(String ^title,
           String ^text); // of the operator
void
RemoveMessages(std::wstring const &conversation);
//
// The names and values of a text such as a=1&b=2.
//
std::map<std::wstring,
         std::wstring>
ReadArguments(std::wstring const &text);

void
RegisterTasks();
void
RunTask(Windows::ApplicationModel::Activation::BackgroundActivatedEventArgs ^args);
} // namespace Microsoft::Apps::Messaging
