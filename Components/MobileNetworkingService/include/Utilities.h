/*++

Module Name:

    Utilities.h

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#pragma once

class Utilities
{
  public:
    static void
    RegSetValueAndCreateKeyIfNeeded(const wchar_t *key,
                                    const wchar_t *valueName,
                                    const wchar_t *value);
    static int
    DoesDirectoryExist(const wchar_t *dirName);
    static int
    DoesFileExist(const wchar_t *filName);
};
