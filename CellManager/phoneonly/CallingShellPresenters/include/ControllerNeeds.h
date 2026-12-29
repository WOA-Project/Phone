/*++

Module Name:

    ControllerNeeds.h

Abstract:

    What the controller calls in the slices that had no header when it was written. An owner who
    publishes a header takes the part over: move the declaration there, include it here and delete
    it from this file.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "BootDelayNotifier.h"
#include "CallInfoItem.h"
#include "CallMonitor.h"
#include "CallProgressPresenter.h"
#include "CallReminder.h"
#include "Controller.h"
#include "DeferredCall.h"
#include "IncomingCallRingtoneManager.h"
#include "Launcher.h"
#include "NoticePresenter.h"
#include "ResourceText.h"
#include "ShellStates.h"
#include "Text.h"
