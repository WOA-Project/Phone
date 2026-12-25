/*++

Module Name:

    Notifications.h

Abstract:

    Notifications of missed calls and voicemail, the tile and the tones.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Phone.h"

namespace CallsApp
{
void
PlayKey(wchar_t key);
void
UpdateTile(int missed,
           int voicemails);
void
ShowMissedCall(Call const &call,
               Line const *line);
void
ShowVoicemail(int count);
void
TellMissedCalls(std::vector<Call> const &calls);
void
RegisterTasks();
bool RunTask(Windows::ApplicationModel::Activation::BackgroundActivatedEventArgs ^args);
} // namespace CallsApp
