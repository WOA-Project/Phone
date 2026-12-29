/*++

Module Name:

    Manager.cpp

Abstract:

    The connection manager of Windows. These functions of wcmapi.dll are in no header.

--*/

#include "Manager.h"
#include <algorithm>
#include <iterator>

ConnectionManager::ConnectionManager()
{
    const HMODULE module = LoadLibraryExW(L"wcmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module != nullptr)
    {
        m_open = reinterpret_cast<OpenHandle>(GetProcAddress(module, "WcmOpenHandle"));
        m_close = reinterpret_cast<CloseHandle>(GetProcAddress(module, "WcmCloseHandle"));
        m_set = reinterpret_cast<SetParameter>(GetProcAddress(module, "WcmSetParameter"));
    }
}

DWORD ConnectionManager::SetQuality(const ManualNetworkQualityData &data)
{
    if ((m_open == nullptr) || (m_close == nullptr) || (m_set == nullptr))
    {
        return ERROR_PROC_NOT_FOUND;
    }

    //
    // Opened every time: a handle does not outlive a restart of the connection manager
    //
    DWORD negotiated;
    HANDLE handle;
    DWORD error = m_open(1, nullptr, &negotiated, &handle);
    if (error == ERROR_SUCCESS)
    {
        error = m_set(handle, nullptr, nullptr, ManualNetworkQualityParameter, nullptr, sizeof(data), &data);
        m_close(handle, nullptr);
    }
    return error;
}

bool ConnectionManager::KnowsPreferCellular()
{
    static const WCHAR Name[] = L"PreferCellularOverWiFi";

    WCHAR path[MAX_PATH];
    const UINT length = GetSystemDirectoryW(path, ARRAYSIZE(path));
    if ((length == 0) || (length >= ARRAYSIZE(path)) || (wcscat_s(path, L"\\wcmsvc.dll") != 0))
    {
        return false;
    }

    bool found = false;
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE)
    {
        LARGE_INTEGER size;
        const HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if ((mapping != nullptr) && GetFileSizeEx(file, &size))
        {
            const BYTE *view = static_cast<const BYTE *>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
            if (view != nullptr)
            {
                const BYTE *name = reinterpret_cast<const BYTE *>(Name);
                const BYTE *end = view + size.QuadPart;
                found = std::search(view, end, name, name + sizeof(Name)) != end;
                UnmapViewOfFile(view);
            }
        }
        if (mapping != nullptr)
        {
            ::CloseHandle(mapping);
        }
        ::CloseHandle(file);
    }
    return found;
}
