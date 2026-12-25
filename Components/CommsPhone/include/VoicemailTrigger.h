/*++

Module Name:

    VoicemailTrigger.h

Abstract:

    The trigger for a background task that runs when there is new voicemail.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include <unknwn.h>

//
// An IBackgroundTrigger. Current builds of Windows still have the event, but their PhoneTrigger
// refuses this type.
//
HRESULT
CreateVoicemailTrigger(IUnknown **trigger);
