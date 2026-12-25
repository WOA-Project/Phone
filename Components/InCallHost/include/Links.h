/*++

Module Name:

    Links.h

Abstract:

    The other apps that the call window opens. Some of them are not in desktop Windows.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <inspectable.h>
#include <string>

//
// In place of RoGetActivationFactory for the two classes that open apps. False: another class.
//
bool
GetLinkFactory(HSTRING name,
               REFIID id,
               void **factory);

//
// Opens an address in the app for it, a moment later. False: there is none.
//
bool
OpenLink(const std::wstring &address);

//
// Test: is told what would be opened, and nothing is.
//
void
SetTestLinks(void (*report)(const wchar_t *text));
