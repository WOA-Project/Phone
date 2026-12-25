/*++

Module Name:

    Texts.h

Abstract:

    "Text reply": MessagingSmsTransport.dll of the phone, which desktop Windows does not have.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>

//
// CallingShellPresenters.dll loads it late, with the first reply. After this it never does.
//
void
PatchTexts(HMODULE module);

//
// Test: is told what would be sent, and nothing is.
//
void
SetTestTexts(void (*report)(const wchar_t *text));
