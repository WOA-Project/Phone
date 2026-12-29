/*++

Module Name:

    StateSeparation.cpp

Abstract:

    Values below one of the persistent registry paths of MobileNetworking.dll.

--*/

#include "pch.h"
#include "StateSeparation.h"

StateSeparation::StateSeparation(_REG_ROOT_PATH rootPath)
{
    if (GetPersistentRegPathWstring(rootPath, nullptr, m_rootPath) != ERROR_SUCCESS)
    {
        throw std::exception();
    }
}

std::wstring StateSeparation::GetPath(PCWSTR subKey) const
{
    std::wstring path(m_rootPath);

    if ((subKey != nullptr) && (*subKey != L'\0'))
    {
        path = path + L"\\" + subKey;
    }
    return path;
}

LSTATUS StateSeparation::GetDWORD(PCWSTR subKey, PCWSTR valueName, ULONG *data) const
{
    try
    {
        std::wstring path = GetPath(subKey);
        DWORD size = sizeof(*data);

        return RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), valueName, RRF_RT_DWORD, nullptr, data, &size);
    }
    catch (const std::exception&)
    {
        return ERROR_GEN_FAILURE;
    }
}

LSTATUS StateSeparation::GetString(PCWSTR subKey, PCWSTR valueName, std::wstring& data) const
{
    try
    {
        std::wstring path = GetPath(subKey);
        std::wstring buffer;
        DWORD size = 1024;
        LSTATUS error;

        for (int attempt = 0;; ++attempt)
        {
            buffer.resize(size / sizeof(WCHAR));
            error = RegGetValueW(
                HKEY_LOCAL_MACHINE, path.c_str(), valueName, RRF_RT_REG_SZ, nullptr, &buffer[0], &size);
            if ((error != ERROR_MORE_DATA) || (attempt >= 3))
            {
                break;
            }
        }
        if (error == ERROR_SUCCESS)
        {
            buffer.resize((size / sizeof(WCHAR)) - 1);
            data = std::move(buffer);
        }
        return error;
    }
    catch (const std::exception&)
    {
        return ERROR_GEN_FAILURE;
    }
}

LSTATUS StateSeparation::SetDWORD(PCWSTR subKey, PCWSTR valueName, ULONG data) const
{
    try
    {
        std::wstring path = GetPath(subKey);

        return RegSetKeyValueW(HKEY_LOCAL_MACHINE, path.c_str(), valueName, REG_DWORD, &data, sizeof(data));
    }
    catch (const std::exception&)
    {
        return ERROR_GEN_FAILURE;
    }
}
