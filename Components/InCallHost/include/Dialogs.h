/*++

Module Name:

    Dialogs.h

Abstract:

    The dialogs of this program itself. The messages of the phone service are in ActionDialogs.h.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <string>
#include <vector>

//
// Shows the kind of dialog that Windows uses itself, and returns the number of the button, or -1 if
// it was closed. Without buttons it has the "Close" of Windows. The last button is the one of Esc and
// Enter.
//
int
ShowDialog(const std::wstring &title,
           const std::wstring &text,
           const std::vector<std::wstring> &buttons = {});

//
// Current phone services tell only their listeners about two of the errors of a call. From now on
// the line adapter hears of them too, and shows them.
//
void
WatchPhoneErrors();
