/*++

Module Name:

    Simulate.h

Abstract:

    Test only: a Windows that looks different, for this process alone. Words, separated by
    spaces: light, dark, contrast, small (100 % scale).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>

//
// Before XAML starts.
//
void
Simulate(const wchar_t *looks);
