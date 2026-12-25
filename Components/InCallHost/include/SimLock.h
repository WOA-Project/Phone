/*++

Module Name:

    SimLock.h

Abstract:

    Opens the SIM PIN page when the SIM is locked.

Environment:

    User mode, ARM64

--*/

#pragma once

//
// Asks for the PIN of a locked SIM from now on, on a thread of its own.
//
void
WatchSimLock();
