/*++

Module Name:

    RegistryValues.cpp

Abstract:

    See RegistryValues.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "RegistryValues.h"
#include <vector>

namespace
{
//
// REG_NONE stands for a value that was not there.
//
struct Data
{
    DWORD Type = REG_NONE;
    std::vector<BYTE> Bytes;
};

DWORD Read(const PrivilegedKey& key, PCWSTR name, Data *data)
{
    DWORD size = 0;
    DWORD error = RegQueryValueExW(key.Get(), name, nullptr, &data->Type, nullptr, &size);
    if (error == ERROR_SUCCESS)
    {
        data->Bytes.resize(size);
        error = RegQueryValueExW(key.Get(), name, nullptr, &data->Type, data->Bytes.data(), &size);
    }
    return error;
}

bool Holds(const Data& data, DWORD value)
{
    return (data.Type == REG_DWORD) && (data.Bytes.size() == sizeof(value)) &&
           (memcmp(data.Bytes.data(), &value, sizeof(value)) == 0);
}

//
// The names of values may contain backslashes.
//
std::wstring SavedName(const RegistryNumber& number)
{
    return std::wstring(number.Key) + L"\\" + number.Name;
}
}

DWORD InstallNumbers(const RegistryNumber *numbers, size_t count, PCWSTR savedKey)
{
    const PrivilegedKey saved(savedKey);
    if (saved.Error() != ERROR_SUCCESS)
    {
        return saved.Error();
    }
    for (size_t i = 0; i < count; i++)
    {
        const RegistryNumber& number = numbers[i];
        if (!KeyExists(number.Key))
        {
            return Report(ERROR_FILE_NOT_FOUND, number.Key);
        }
        const PrivilegedKey key(number.Key);
        if (key.Error() != ERROR_SUCCESS)
        {
            return key.Error();
        }

        //
        // Kept only the first time. After that the value is ours, or an update of Windows has put it back.
        //
        Data before;
        const std::wstring name = SavedName(number);
        const DWORD kept = Read(saved, name.c_str(), &before);
        if (kept == ERROR_FILE_NOT_FOUND)
        {
            before = Data();
            const DWORD error = Read(key, number.Name, &before);
            if ((error != ERROR_SUCCESS) && (error != ERROR_FILE_NOT_FOUND))
            {
                return Report(error, name);
            }
            if (Holds(before, number.Value))
            {
                continue; // not ours, so it also stays
            }
            if (error == ERROR_FILE_NOT_FOUND)
            {
                before = Data();
            }
            if (!saved.Set(name.c_str(), before.Type, before.Bytes.data(), before.Bytes.size()))
            {
                return ERROR_ACCESS_DENIED;
            }
        }
        else if (kept != ERROR_SUCCESS)
        {
            return Report(kept, savedKey);
        }
        if (!key.SetNumber(number.Name, number.Value))
        {
            return ERROR_ACCESS_DENIED;
        }
    }
    return ERROR_SUCCESS;
}

DWORD RemoveNumbers(const RegistryNumber *numbers, size_t count, PCWSTR savedKey)
{
    if (!KeyExists(savedKey))
    {
        return ERROR_SUCCESS;
    }
    {
        const PrivilegedKey saved(savedKey);
        if (saved.Error() != ERROR_SUCCESS)
        {
            return saved.Error();
        }
        for (size_t i = 0; i < count; i++)
        {
            const RegistryNumber& number = numbers[i];
            const std::wstring name = SavedName(number);
            Data before;
            const DWORD kept = Read(saved, name.c_str(), &before);
            if (kept == ERROR_FILE_NOT_FOUND)
            {
                continue; // was never changed
            }
            if (kept != ERROR_SUCCESS)
            {
                return Report(kept, savedKey);
            }
            if (!KeyExists(number.Key))
            {
                continue;
            }
            const PrivilegedKey key(number.Key);
            if (key.Error() != ERROR_SUCCESS)
            {
                return key.Error();
            }
            Data current;
            if ((Read(key, number.Name, &current) != ERROR_SUCCESS) || !Holds(current, number.Value))
            {
                continue; // somebody else has changed it
            }
            if (before.Type == REG_NONE)
            {
                const DWORD error = RegDeleteValueW(key.Get(), number.Name);
                if (error != ERROR_SUCCESS)
                {
                    return Report(error, name);
                }
            }
            else if (!key.Set(number.Name, before.Type, before.Bytes.data(), before.Bytes.size()))
            {
                return ERROR_ACCESS_DENIED;
            }
        }
    }
    return DeleteKeyTree(savedKey);
}
