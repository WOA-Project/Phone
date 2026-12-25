/*++

Module Name:

    SimToolkit.h

Abstract:

    Opens the SIM Toolkit app when UtkService asks for it.

Environment:

    User mode, ARM64

--*/

#pragma once

//
// Opens the menus of the SIM whenever UtkService asks for it from now on, on a thread of its own.
// Tests give what to do instead.
//
void
WatchSimToolkit(void (*open)() = nullptr);
