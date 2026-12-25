/*++

Module Name:

    Tasks.h

Abstract:

    The background tasks of the app: when they run and what the ones without a page do.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace Microsoft::Apps::Messaging
{
//
// All tasks but the one for changes of a line. Those that are there already stay.
//
Task<void>
RegisterTasks();

//
// With one tile for each SIM the tiles have the names of the lines, and have to follow them.
//
Task<void>
WatchLines(bool watch);

//
// Asks once to be the app that gets the new messages. The timer repeats it until that worked.
//
Task<void>
EnsureDefault();

//
// Deletes what the Skype of older versions left on the device. Done once, and given up after ten
// failures.
//
Task<void>
RemovePrivateData();

//
// The app came with Windows: does before the first start what the first start would do.
//
Task<void>
SetUp();

void
RunTask(Windows::ApplicationModel::Activation::BackgroundActivatedEventArgs ^args);

extern wchar_t const TimerTask[];
extern wchar_t const LineTask[];
extern wchar_t const ServicingTask[];
extern wchar_t const TimeZoneTask[];
} // namespace Microsoft::Apps::Messaging
