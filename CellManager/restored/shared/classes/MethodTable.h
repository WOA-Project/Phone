/*++

Module Name:

    MethodTable.h

Abstract:

    Replaces one method of one COM object of Windows. The object gets a copy of its method table with the new entry, so no code
    of Windows is changed, and objects that did not come this way are not touched.

    The copies are never freed, there is one for every table of Windows.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

HRESULT ReplaceMethod(void *object, UINT slot, void *method);

//
// The method of Windows behind a replaced one
//
void *WindowsMethod(void *object, UINT slot);

//
// Loads a module of Windows by its full path, and keeps it.
//
HMODULE LoadWindowsModule(PCWSTR name);

//
// Objects of Windows have methods of this module now, it has to stay.
//
void StayLoaded();
