/*++

Module Name:

    PhoneUtil.cpp

Abstract:

    Functions of the PhoneUtil.dll beside this module. That of Windows lost them in 25300.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "LineShim.h"

FARPROC GetPhoneUtilFunction(PCSTR name)
{
    static const HMODULE module = [] {
        WCHAR path[MAX_PATH];
        const DWORD length = GetModuleFileNameW(g_module, path, ARRAYSIZE(path));
        WCHAR *file = ((length != 0) && (length < ARRAYSIZE(path))) ? wcsrchr(path, L'\\') : nullptr;
        if ((file == nullptr) || (wcscpy_s(file + 1, path + ARRAYSIZE(path) - file - 1, L"PhoneUtil.dll") != 0))
        {
            return HMODULE();
        }
        return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    }();
    return (module != nullptr) ? GetProcAddress(module, name) : nullptr;
}
