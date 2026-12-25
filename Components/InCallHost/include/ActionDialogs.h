/*++

Module Name:

    ActionDialogs.h

Abstract:

    The messages of the phone service, such as the answer to a network code.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <winrt/Windows.UI.Xaml.Markup.h>

//
// Loads the original page. To be called on the thread of the windows, before the texts are loaded.
//
void
LoadActionDialogs();

winrt::Windows::UI::Xaml::Markup::IXamlMetadataProvider
ActionDialogTypes();

//
// Shows what the phone service has to say from now on. In the test it shows one of its own.
//
void
WatchPhoneDialogs();

void
ShowTestDialog();

bool
TranslateForDialogs(const MSG *message);
