/*++

Module Name:

    PhoneDialogEvent.h

Abstract:

    How the phone service shows a dialog. A service has no desktop, so CellularLineAdapter.dll sets
    an event. InCallHost.exe waits for it in the session of the user, asks for the dialog
    (ChannelNextDialog), shows it and sends the answer (ChannelStoreNotification).

Environment:

    User mode, ARM64

--*/

#pragma once

//
// The name of the event. The number of the session follows.
//
#define PHONE_DIALOG_EVENT L"Global\\LumiaWoA-PhoneDialog-"
