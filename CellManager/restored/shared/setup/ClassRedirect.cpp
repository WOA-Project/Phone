/*++

Module Name:

    ClassRedirect.cpp

Abstract:

    See ClassRedirect.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "ClassRedirect.h"

namespace
{
const WCHAR SavedPath[] = L"WindowsPath";
const WCHAR SavedModule[] = L"Module";

bool IsSame(const std::wstring& one, const std::wstring& other)
{
    return _wcsicmp(one.c_str(), other.c_str()) == 0;
}

//
// As it is written, "%SystemRoot%" stays.
//
DWORD ReadPath(PCWSTR path, PCWSTR name, std::wstring *text, DWORD *type)
{
    WCHAR buffer[1024];
    DWORD size = sizeof(buffer);
    const DWORD error = RegGetValueW(HKEY_LOCAL_MACHINE, path, name,
                                     RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, type, buffer, &size);
    if (error == ERROR_SUCCESS)
    {
        *text = buffer;
    }
    return error;
}
}

DWORD InstallRedirect(const ClassRedirect& redirect, const std::wstring& source)
{
    const std::wstring module = source + redirect.Module;
    if (!FileExists(module))
    {
        return Report(ERROR_FILE_NOT_FOUND, module);
    }
    std::wstring current;
    DWORD type;
    DWORD error = ReadPath(redirect.ClassKey, redirect.Value, &current, &type);
    if (error != ERROR_SUCCESS)
    {
        return Report(error, redirect.ClassKey); // this version of Windows does not have the class
    }

    //
    // An update of the package finds the path of the one before, an update of Windows its own path again.
    //
    std::wstring before;
    DWORD ignored;
    ReadPath(redirect.SavedKey, SavedModule, &before, &ignored);
    const PrivilegedKey saved(redirect.SavedKey);
    if (saved.Error() != ERROR_SUCCESS)
    {
        return saved.Error();
    }
    if ((before.empty() || !IsSame(current, before)) && !saved.SetText(SavedPath, current, type))
    {
        return ERROR_ACCESS_DENIED;
    }
    return (saved.SetText(SavedModule, module) && PrivilegedKey(redirect.ClassKey).SetText(redirect.Value, module, type))
               ? ERROR_SUCCESS
               : ERROR_ACCESS_DENIED;
}

DWORD RemoveRedirect(const ClassRedirect& redirect)
{
    if (!KeyExists(redirect.SavedKey))
    {
        return ERROR_SUCCESS;
    }
    std::wstring module;
    std::wstring original;
    std::wstring current;
    DWORD type;
    DWORD ignored;
    if ((ReadPath(redirect.SavedKey, SavedModule, &module, &ignored) == ERROR_SUCCESS) &&
        (ReadPath(redirect.SavedKey, SavedPath, &original, &type) == ERROR_SUCCESS) &&
        (ReadPath(redirect.ClassKey, redirect.Value, &current, &ignored) == ERROR_SUCCESS) && IsSame(current, module) &&
        !PrivilegedKey(redirect.ClassKey).SetText(redirect.Value, original, type))
    {
        return ERROR_ACCESS_DENIED;
    }
    return DeleteKeyTree(redirect.SavedKey);
}
