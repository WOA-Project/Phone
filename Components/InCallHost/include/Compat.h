/*++

Module Name:

    Compat.h

Abstract:

    What the call window of build 19041 expects of Windows and current desktop Windows does
    differently. The original DLLs stay as they are; their imports are pointed at these
    functions once they are loaded.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <inspectable.h>

//
// Before the first page is made: the CoreWindow that XAML created for this thread.
//
void
SetIslandWindow(::IUnknown *coreWindow);

//
// Where the registry calls go. Test: a key that everything goes to, or null.
//
void
SetTestRegistry(HKEY root);

//
// After the pages are made: what the shell of the phone did with the owner of their behaviour.
// Without it "Add call" and replying by text stay off, and there are no pictures of contacts.
//
bool
StartStore();

void
PatchImports(HMODULE module);

//
// The same for one function of a DLL that the module only loads when it needs it. That DLL does not
// have to exist then.
//
void
PatchLateImport(HMODULE module,
                const char *name,
                void *function);
