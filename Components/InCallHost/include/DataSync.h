/*++

Module Name:

    DataSync.h

Abstract:

    Starts the backup of the call history once the user switches it on.

Environment:

    User mode, ARM64

--*/

#pragma once

//
// Follows the switches of the settings app from now on, on a thread of its own.
//
void
WatchDataSync();
