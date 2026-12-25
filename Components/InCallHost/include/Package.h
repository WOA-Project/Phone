/*++

Module Name:

    Package.h

Abstract:

    Finds the packages of the other phone apps, and starts them.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <string>

//
// The app of an installed package by the name of the package, whoever signed it, or empty. The app
// has to be called App.
//
std::wstring
FindApp(const wchar_t *package);

//
// Opens an app. With an address it is opened as for a link, and the arguments do not count. COM has
// to be there.
//
bool
OpenApp(const std::wstring &app,
        const wchar_t *arguments,
        const wchar_t *address = nullptr);
