/*++

Module Name:

    Wrapper.h

Abstract:

    Lets the desktop host acquire the presenter store that CallingControls
    creates while activating its wrapper.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <activation.h>
#include "Store.h"

//
// The wrapper holds its own reference. The host needs one to call Shutdown
// on the same store before it closes the dispatcher.
//
extern "C" HRESULT WINAPI ActivateCallStoreWrapper(
    IActivationFactory *factory,
    IInspectable **wrapper,
    ICallingShellPresenterStore **store);

//
// Called by the store factory during activation.
//
HRESULT CaptureCallStore(ICallingShellPresenterStore *store);
