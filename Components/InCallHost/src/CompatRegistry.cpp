/*++

Module Name:

    CompatRegistry.cpp

Abstract:

    The registry keys that the phone let every program write to.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "CompatInternal.h"

namespace
{
//
// The registry
// The phone let the shell write below HKLM\Software\Microsoft\Phone. Here only administrators can,
// so a key that is there is opened for reading, and one that is not is looked for, and made, in the
// same place of the user. New builds do not even let users read there (the package allows it for
// Settings), so a key that is refused counts as not there.
//

HKEY g_test;

HKEY
Root(HKEY key)
{
    return g_test && (key == HKEY_LOCAL_MACHINE || key == HKEY_CURRENT_USER) ? g_test : key;
}

bool
IsPhoneKey(HKEY key,
           LPCWSTR name)
{
    const WCHAR phone[] = L"Software\\Microsoft\\Phone";
    return !g_test && key == HKEY_LOCAL_MACHINE && name &&
           !_wcsnicmp(name, phone, ARRAYSIZE(phone) - 1);
}

} // namespace

LSTATUS WINAPI
OpenKey(HKEY key,
        LPCWSTR name,
        DWORD options,
        REGSAM access,
        PHKEY result)
{
    LSTATUS error = RegOpenKeyExW(Root(key), name, options, access, result);
    if (error == ERROR_ACCESS_DENIED && IsPhoneKey(key, name))
    {
        error = RegOpenKeyExW(key, name, options, KEY_READ | (access & KEY_WOW64_RES), result);
    }
    if ((error == ERROR_FILE_NOT_FOUND || error == ERROR_ACCESS_DENIED) && IsPhoneKey(key, name))
    {
        error = RegOpenKeyExW(HKEY_CURRENT_USER, name, options, access, result);
    }
    return error;
}

LSTATUS WINAPI
CreateKey(HKEY key,
          LPCWSTR name,
          DWORD reserved,
          LPWSTR type,
          DWORD options,
          REGSAM access,
          const LPSECURITY_ATTRIBUTES security,
          PHKEY result,
          LPDWORD disposition)
{
    LSTATUS error =
        RegCreateKeyExW(Root(key), name, reserved, type, g_test ? REG_OPTION_VOLATILE : options,
                        access, security, result, disposition);
    if (error != ERROR_ACCESS_DENIED || !IsPhoneKey(key, name))
    {
        return error;
    }
    error = RegOpenKeyExW(key, name, 0, KEY_READ | (access & KEY_WOW64_RES), result);
    if (!error && disposition)
    {
        *disposition = REG_OPENED_EXISTING_KEY;
    }
    return error ? RegCreateKeyExW(HKEY_CURRENT_USER, name, reserved, type, options, access,
                                   security, result, disposition)
                 : error;
}

LSTATUS WINAPI
GetValue(HKEY key,
         LPCWSTR name,
         LPCWSTR value,
         DWORD flags,
         LPDWORD type,
         PVOID data,
         LPDWORD size)
{
    const DWORD room = size ? *size : 0;
    LSTATUS error = RegGetValueW(Root(key), name, value, flags, type, data, size);
    if ((error != ERROR_FILE_NOT_FOUND && error != ERROR_ACCESS_DENIED) || !IsPhoneKey(key, name))
    {
        return error;
    }
    if (size)
    {
        *size = room;
    }
    return RegGetValueW(HKEY_CURRENT_USER, name, value, flags, type, data, size);
}

void
SetIslandWindow(::IUnknown *coreWindow)
{
    if (coreWindow)
    {
        coreWindow->AddRef();
    }
    g_view.Window = coreWindow;
}

void
SetTestRegistry(HKEY root)
{
    g_test = root;
}
