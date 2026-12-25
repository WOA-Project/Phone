/*++

Module Name:

    SimToolkitEvent.h

Abstract:

    How the SIM Toolkit app of Andromeda is opened. A service can not start an app in the session of
    the user, so ShellChromeAPI.dll, which UtkService calls for that, sets an event. InCallHost.exe
    waits for it and opens the app.

Environment:

    User mode, ARM and ARM64

--*/

#pragma once

//
// The name of the event. The number of the session follows.
//
#define SIM_TOOLKIT_EVENT L"Global\\LumiaWoA-SimToolkit-"
