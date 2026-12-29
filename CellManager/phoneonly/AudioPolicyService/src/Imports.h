/*++

Module Name:

    Imports.h

Abstract:

    Exchanges imported functions of a loaded module.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>

//
// Which function an import gets instead. S_FALSE: it stays as it is. A failure ends the whole exchange.
//
using ImportFinder = HRESULT (*)(void *context, PCSTR name, const void **function);

//
// Asks for everything that module imports from importedDll, ordinary and delayed. Nothing changes if finder fails.
//
HRESULT ExchangeImports(HMODULE module, PCSTR importedDll, ImportFinder finder, void *context);
