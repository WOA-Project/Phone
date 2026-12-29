/*++

Module Name:

    DiagnoseCommand.h

Abstract:

    netsh mbn diagnose [interface=]<name>

Environment:

    User mode, ARM64. In netsh.exe

--*/

#pragma once

#include <windows.h>

extern HINSTANCE g_module;

//
// The arguments are the ones behind "diagnose".
//
DWORD DiagnoseCommand(PWSTR *arguments, DWORD count);
DWORD ShowDiagnoseUsage();
