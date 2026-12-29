/*++

Module Name:

    RegistryValues.h

Abstract:

    Numbers in the registry that a package sets, in keys that Windows has too. What was there before is kept and comes back with
    the removal, unless somebody has changed the value since.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#pragma once
#include "PackageSetup.h"

struct RegistryNumber
{
    PCWSTR Key; // below HKEY_LOCAL_MACHINE, has to exist in Windows
    PCWSTR Name;
    DWORD Value;
};

//
// savedKey: where the values from before are kept. Belongs to the package alone.
//
DWORD InstallNumbers(const RegistryNumber *numbers, size_t count, PCWSTR savedKey);
DWORD RemoveNumbers(const RegistryNumber *numbers, size_t count, PCWSTR savedKey);
