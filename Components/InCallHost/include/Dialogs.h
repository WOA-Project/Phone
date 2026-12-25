/*++

Module Name:

    Dialogs.h

Abstract:

    The dialogs of the phone service, and those of this program.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <functional>
#include <string>
#include <vector>

//
// Shows the kind of dialog that Windows uses itself, and returns the number of the button, or -1 if
// it was closed. Without buttons it has the "Close" of Windows. The last button is the one of Esc and
// Enter. It closes by itself when it is not needed any more.
//
int
ShowDialog(const std::wstring &title,
           const std::wstring &text,
           const std::vector<std::wstring> &buttons = {},
           const std::function<bool()> &needed = nullptr);

//
// Shows the dialogs of the phone service from now on, on threads of their own.
//
void
WatchPhoneDialogs();
