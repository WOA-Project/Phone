/*++

Module Name:

    ClassRedirect.h

Abstract:

    Puts a module of a package in front of one of Windows, for one class: the registration of the class gets the path of the
    module instead, which loads the one of Windows itself. The path of Windows is kept and comes back with the removal.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#pragma once
#include "PackageSetup.h"

struct ClassRedirect
{
    PCWSTR ClassKey; // with the path of the module
    PCWSTR Value;    // null: the default value
    PCWSTR SavedKey; // for the path of Windows
    PCWSTR Module;   // file name in the folder of the setup program
};

DWORD InstallRedirect(const ClassRedirect& redirect, const std::wstring& source);
DWORD RemoveRedirect(const ClassRedirect& redirect);
