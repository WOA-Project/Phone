/*++

Module Name:

    Utilities.cpp

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#include "Utilities.h"
#include <Windows.h>

BOOL
Utilities::DoesDirectoryExist(const wchar_t *dirName)
{
    if (dirName == nullptr)
    {
        return FALSE;
    }

    const DWORD attribs = ::GetFileAttributesW(dirName);

    if (attribs == INVALID_FILE_ATTRIBUTES)
    {
        return FALSE;
    }

    return ((attribs & FILE_ATTRIBUTE_DIRECTORY) != 0) ? TRUE : FALSE;
}

BOOL
Utilities::DoesFileExist(const wchar_t *fileName)
{
    if (fileName == nullptr)
    {
        return FALSE;
    }

    const DWORD attribs = ::GetFileAttributesW(fileName);

    if (attribs == INVALID_FILE_ATTRIBUTES)
    {
        return FALSE;
    }

    return ((attribs & FILE_ATTRIBUTE_DIRECTORY) == 0) ? TRUE : FALSE;
}

void
Utilities::RegSetValueAndCreateKeyIfNeeded(const wchar_t *key,
                                           const wchar_t *valueName,
                                           const wchar_t *value)
{
    if (key == nullptr || valueName == nullptr || value == nullptr)
    {
        return;
    }

    HKEY hKey = nullptr;

    LONG status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_SET_VALUE, &hKey);

    if (status != ERROR_SUCCESS)
    {
        status = RegCreateKeyExW(HKEY_LOCAL_MACHINE, key, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                 KEY_SET_VALUE, nullptr, &hKey, nullptr);

        if (status != ERROR_SUCCESS || hKey == nullptr)
        {
            return;
        }
    }

    const DWORD valueSize = static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t));

    RegSetValueExW(hKey, valueName, 0, REG_SZ, reinterpret_cast<const BYTE *>(value), valueSize);

    RegCloseKey(hKey);
}
