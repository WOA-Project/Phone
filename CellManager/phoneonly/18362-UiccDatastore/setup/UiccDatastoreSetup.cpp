/*++

Module Name:

    UiccDatastoreSetup.cpp

Abstract:

    Creates the empty UICC datastore keys for CellularAPI with inherited
    permissions. The shared setup code removes the installation record after a
    successful undo.

--*/

#include "UiccPlan.h"
#include "PackageSetup.h"
#include <ktmw32.h>

#pragma comment(lib, "KtmW32.lib")

namespace
{
constexpr WCHAR StateKey[] = L"SOFTWARE\\CellManager\\Setup\\UiccDatastoreSetup";
constexpr WCHAR CreatedKeys[] = L"CreatedKeys";

bool Missing(LSTATUS status)
{
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

class WindowsStorage final : public PhoneUicc::Storage
{
    HANDLE m_transaction;

public:
    explicit WindowsStorage(HANDLE transaction) :
        m_transaction(transaction)
    {
    }

    //
    // Check the paths that this edition of Windows uses for the datastore.
    //
    DWORD Resolve(ULONG index, std::wstring& path) override
    {
        HMODULE module = LoadLibraryExW(L"mobilenetworking.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module)
        {
            return GetLastError();
        }

        using GetPath = ULONG (WINAPI *)(ULONG, PCWSTR, ULONG *, PWSTR);
        auto resolve = reinterpret_cast<GetPath>(
            reinterpret_cast<void *>(GetProcAddress(module, "GetPersistentRegPath")));

        WCHAR buffer[512] = {};
        ULONG length = ARRAYSIZE(buffer);
        DWORD status = resolve ? resolve(index, nullptr, &length, buffer) : ERROR_PROC_NOT_FOUND;
        FreeLibrary(module);
        if (status != ERROR_SUCCESS)
        {
            return status;
        }

        if (length < 2 || length > ARRAYSIZE(buffer) || wcsnlen(buffer, length) != length - 1)
        {
            return ERROR_INVALID_DATA;
        }

        path.assign(buffer, length - 1);
        return ERROR_SUCCESS;
    }

    DWORD LoadMask(DWORD& mask) override
    {
        mask = 0;
        DWORD bytes = sizeof(mask);
        HKEY key = nullptr;
        LSTATUS status = RegOpenKeyTransactedW(HKEY_LOCAL_MACHINE, StateKey, 0, KEY_QUERY_VALUE, &key,
                                               m_transaction, nullptr);
        if (status == ERROR_SUCCESS)
        {
            status = RegGetValueW(key, nullptr, CreatedKeys, RRF_RT_REG_DWORD, nullptr, &mask, &bytes);
            RegCloseKey(key);
        }

        if (Missing(status))
        {
            return ERROR_SUCCESS;
        }

        if (status == ERROR_SUCCESS && bytes != sizeof(mask))
        {
            return ERROR_INVALID_DATA;
        }

        return status;
    }

    DWORD SaveMask(DWORD mask) override
    {
        HKEY key = nullptr;
        LSTATUS status = RegCreateKeyTransactedW(HKEY_LOCAL_MACHINE, StateKey, 0, nullptr, 0, KEY_SET_VALUE,
                                                 nullptr, &key, nullptr, m_transaction, nullptr);
        if (status == ERROR_SUCCESS)
        {
            status = RegSetValueExW(key, CreatedKeys, 0, REG_DWORD,
                                    reinterpret_cast<const BYTE *>(&mask), sizeof(mask));
            RegCloseKey(key);
        }

        return status;
    }

    DWORD Ensure(PCWSTR path, bool& created) override
    {
        HKEY key = nullptr;
        DWORD disposition = 0;
        LSTATUS status = RegCreateKeyTransactedW(HKEY_LOCAL_MACHINE, path, 0, nullptr, 0, KEY_QUERY_VALUE,
                                                 nullptr, &key, &disposition, m_transaction, nullptr);
        created = status == ERROR_SUCCESS && disposition == REG_CREATED_NEW_KEY;
        if (key)
        {
            RegCloseKey(key);
        }

        return status;
    }

    DWORD DropEmpty(PCWSTR path) override
    {
        HKEY key = nullptr;
        LSTATUS status = RegOpenKeyTransactedW(HKEY_LOCAL_MACHINE, path, 0, KEY_QUERY_VALUE, &key,
                                               m_transaction, nullptr);
        if (Missing(status))
        {
            return ERROR_SUCCESS;
        }

        if (status != ERROR_SUCCESS)
        {
            return status;
        }

        //
        // Count subkeys and values without reading card records. Check the
        // counts and remove the key in the same transaction as the mask.
        //
        DWORD children = 0;
        DWORD values = 0;
        status = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &children, nullptr, nullptr,
                                  &values, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_SUCCESS)
        {
            status = children || values ? ERROR_DIR_NOT_EMPTY :
                RegDeleteKeyTransactedW(HKEY_LOCAL_MACHINE, path, KEY_WOW64_64KEY, 0, m_transaction, nullptr);
        }

        RegCloseKey(key);
        return Missing(status) ? ERROR_SUCCESS : status;
    }
};

//
// Commit the registry changes and the ownership record together.
//
DWORD Apply(DWORD (*plan)(PhoneUicc::Storage&))
{
    HANDLE transaction = CreateTransaction(nullptr, nullptr, 0, 0, 0, 0, nullptr);
    if (transaction == INVALID_HANDLE_VALUE)
    {
        return Report(GetLastError(), L"UiccDatastore");
    }

    WindowsStorage storage(transaction);
    DWORD result;

    try
    {
        result = plan(storage);
    }
    catch (const std::bad_alloc&)
    {
        result = ERROR_NOT_ENOUGH_MEMORY;
    }

    if (!result && !CommitTransaction(transaction))
    {
        result = GetLastError();
    }

    if (result)
    {
        RollbackTransaction(transaction);
    }

    CloseHandle(transaction);
    return result ? Report(result, L"UiccDatastore") : ERROR_SUCCESS;
}

DWORD Install(const std::wstring&, const std::wstring&)
{
    return Apply(PhoneUicc::Install);
}

DWORD Remove(const std::wstring&)
{
    return Apply(PhoneUicc::Remove);
}

void Forget()
{
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup =
    {
        L"UiccDatastoreSetup", L"SWC\\VID_MSHW&PID_0001&SID_0025",
        18362, Install, Remove, Forget, nullptr
    };

    return RunPackageSetup(setup, count, arguments);
}
