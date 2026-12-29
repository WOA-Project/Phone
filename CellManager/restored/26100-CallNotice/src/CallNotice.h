/*++

Module Name:

    CallNotice.h

Abstract:

    The notice for an incoming call showed the name and the logo of the operator until 29639. From 29667 on the class that makes it
    still has both places, but leaves them empty. This fills them in again.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

//
// Objects that this class factory of TelephonyInteractiveUser.dll makes fill in the operator.
//
HRESULT RestoreNotice(IUnknown *classFactory);

//
// The line of a call. call: PH_CALL_INFO, its layout changed between versions.
//
struct CallLine
{
    GUID Id;
    DWORD Kind; // place of the text, see FrontLineText
};
bool FindCallLine(const void *call, CallLine *line);
