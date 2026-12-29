/*++

Module Name:

    Services.h

Abstract:

    The services shared by CallingControls and the desktop call window.

--*/

#pragma once

#include <windows.h>
#include <inspectable.h>

typedef void (WINAPI *CallDisplayCallback)(boolean visible);

//
// Activate CallingShellPresenterStoreWrapper from the original CallingControls
// module. Attach it once on the XAML thread before constructing any pages.
// On the same thread, tear down the pages, then detach before XAML shuts down.
// The optional display callback runs on that thread and must not throw.
//
extern "C" HRESULT WINAPI AttachCallServices(IInspectable *wrapper, CallDisplayCallback onDisplay);
extern "C" HRESULT WINAPI DetachCallServices();
