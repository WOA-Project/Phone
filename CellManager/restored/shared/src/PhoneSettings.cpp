/*++

Module Name:

    PhoneSettings.cpp

Abstract:

    Settings and texts of the phone service. Windows still has most of the texts in
    PhoneServiceRes.dll, in the language of the system. Those it has lost come from the
    PhoneServiceRes.dll of 23595 beside this module, in English.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "DialCodes.h"

const WCHAR SettingsKey[] = L"Settings";
// PerSimSettingsConfig uses a sibling of Settings under Software\Microsoft\Phone.
const WCHAR SimSettingsKey[] = L"PerSIMSettings\\";

namespace
{
const WCHAR PhoneKey[] = L"Software\\Microsoft\\Phone\\";

std::vector<WCHAR> ReadValue(PCWSTR key, PCWSTR name, DWORD type)
{
    const std::wstring path = std::wstring(PhoneKey) + key;
    std::vector<WCHAR> value;
    DWORD size = 0;

    LSTATUS status = RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), name, type, nullptr, nullptr, &size);
    while (status == ERROR_SUCCESS)
    {
        value.assign(size / sizeof(WCHAR) + 2, 0);
        size = static_cast<DWORD>((value.size() - 1) * sizeof(WCHAR));
        status = RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), name, type, nullptr, value.data(), &size);
        if (status == ERROR_SUCCESS)
        {
            return value;
        }
        if (status == ERROR_MORE_DATA)
        {
            status = ERROR_SUCCESS; // it has grown since
        }
    }
    return {};
}

HMODULE LoadOwnTexts()
{
    WCHAR path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(g_module, path, ARRAYSIZE(path));
    WCHAR *file = ((length != 0) && (length < ARRAYSIZE(path))) ? wcsrchr(path, L'\\') : nullptr;
    if ((file == nullptr) || (wcscpy_s(file + 1, path + ARRAYSIZE(path) - file - 1, L"PhoneServiceRes.dll") != 0))
    {
        return nullptr;
    }
    return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
}

//
// The texts are stored with their ending zero.
//
std::wstring LoadText(HMODULE module, UINT id)
{
    PCWSTR found = nullptr;
    const int length = (module != nullptr) ? LoadStringW(module, id, reinterpret_cast<PWSTR>(&found), 0) : 0;
    return (length > 0) ? std::wstring(found, wcsnlen(found, length)) : std::wstring();
}
}

bool HasPhoneNumber(PCWSTR key, PCWSTR name, DWORD& value)
{
    const std::wstring path = std::wstring(PhoneKey) + key;
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), name, RRF_RT_REG_DWORD, nullptr, &value, &size) ==
           ERROR_SUCCESS;
}

DWORD ReadPhoneNumber(PCWSTR key, PCWSTR name, DWORD fallback)
{
    DWORD value;
    return HasPhoneNumber(key, name, value) ? value : fallback;
}

std::wstring ReadPhoneText(PCWSTR key, PCWSTR name)
{
    const std::vector<WCHAR> value = ReadValue(key, name, RRF_RT_REG_SZ);
    return value.empty() ? std::wstring() : std::wstring(value.data());
}

std::vector<std::wstring> ReadPhoneTexts(PCWSTR key, PCWSTR name)
{
    const std::vector<WCHAR> value = ReadValue(key, name, RRF_RT_REG_MULTI_SZ);
    std::vector<std::wstring> texts;
    for (const WCHAR *text = value.data(); !value.empty() && (*text != 0); text += wcslen(text) + 1)
    {
        texts.emplace_back(text);
    }
    return texts;
}

std::wstring PhoneText(UINT id, std::initializer_list<PCWSTR> inserts)
{
    static const HMODULE windowsTexts =
        LoadLibraryExW(L"PhoneServiceRes.dll", nullptr,
                       LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const HMODULE ownTexts = LoadOwnTexts();

    std::wstring text = LoadText(windowsTexts, id);
    if (text.empty())
    {
        text = LoadText(ownTexts, id);
    }
    if (text.empty() || (inserts.size() == 0))
    {
        return text;
    }

    DWORD_PTR values[8];
    size_t count = 0;
    for (PCWSTR insert : inserts)
    {
        if (count < ARRAYSIZE(values))
        {
            values[count++] = reinterpret_cast<DWORD_PTR>(insert);
        }
    }
    while (count < ARRAYSIZE(values))
    {
        values[count++] = reinterpret_cast<DWORD_PTR>(L"");
    }

    PWSTR message = nullptr;
    if (FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ARGUMENT_ARRAY,
                       text.c_str(), 0, 0, reinterpret_cast<PWSTR>(&message), 0,
                       reinterpret_cast<va_list *>(values)) == 0)
    {
        return {};
    }
    const std::wstring result(message);
    LocalFree(message);
    return result;
}
