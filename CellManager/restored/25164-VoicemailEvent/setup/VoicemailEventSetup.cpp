/*++

Module Name:

    VoicemailEventSetup.cpp

Abstract:

    Restores the voicemail event below the existing desktop EventSettings key.
    The event publisher has its own build gate.

--*/

#include "EventPlan.h"
#include "PackageSetup.h"
#include <ktmw32.h>
#include <cstring>

#pragma comment(lib, "KtmW32.lib")

namespace
{
constexpr WCHAR Parent[] =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\BackgroundModel\\EventSettings";
constexpr WCHAR Leaf[] = L"145";
constexpr WCHAR Record[] = L"SOFTWARE\\CellManager\\Setup\\VoicemailEventSetup";
constexpr WCHAR Created[] = L"CreatedLastWrite";

struct Key
{
    HKEY handle = nullptr;

    Key() = default;
    Key(const Key&) = delete;
    Key& operator=(const Key&) = delete;

    ~Key()
    {
        if (handle)
        {
            RegCloseKey(handle);
        }
    }
};

bool Missing(LSTATUS status)
{
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

class WindowsStorage final : public VoicemailEvent::Storage
{
    HANDLE m_transaction;

    LSTATUS Open(Key& key, HKEY root, PCWSTR path, REGSAM access)
    {
        return RegOpenKeyTransactedW(root, path, 0, access, &key.handle, m_transaction, nullptr);
    }

public:
    explicit WindowsStorage(HANDLE transaction) :
        m_transaction(transaction)
    {
    }

    DWORD LoadStamp(ULONGLONG& stamp) override
    {
        Key key;
        stamp = 0;
        LSTATUS status = Open(key, HKEY_LOCAL_MACHINE, Record, KEY_QUERY_VALUE);
        if (Missing(status))
        {
            return ERROR_SUCCESS;
        }

        if (status)
        {
            return status;
        }

        DWORD type = 0, bytes = sizeof(stamp);
        status = RegQueryValueExW(key.handle, Created, nullptr, &type,
                                  reinterpret_cast<BYTE *>(&stamp), &bytes);
        if (Missing(status))
        {
            stamp = 0;
            return ERROR_SUCCESS;
        }

        if (status)
        {
            return status;
        }

        if (type != REG_QWORD || bytes != sizeof(stamp) || !stamp)
        {
            return ERROR_INVALID_DATA;
        }

        return ERROR_SUCCESS;
    }

    DWORD SaveStamp(ULONGLONG stamp) override
    {
        Key key;
        if (!stamp)
        {
            LSTATUS status = Open(key, HKEY_LOCAL_MACHINE, Record, KEY_SET_VALUE);
            if (!status)
            {
                status = RegDeleteValueW(key.handle, Created);
            }

            return Missing(status) ? ERROR_SUCCESS : status;
        }

        LSTATUS status = RegCreateKeyTransactedW(HKEY_LOCAL_MACHINE, Record, 0, nullptr, 0, KEY_SET_VALUE,
                                                 nullptr, &key.handle, nullptr, m_transaction, nullptr);
        if (status)
        {
            return status;
        }

        return RegSetValueExW(key.handle, Created, 0, REG_QWORD,
                              reinterpret_cast<const BYTE *>(&stamp), sizeof(stamp));
    }

    DWORD Inspect(bool& exists, ULONGLONG& stamp, bool& matches) override
    {
        exists = matches = false;
        stamp = 0;
        Key parent, key;
        LSTATUS status = Open(parent, HKEY_LOCAL_MACHINE, Parent, KEY_ENUMERATE_SUB_KEYS);
        if (!status)
        {
            status = Open(key, parent.handle, Leaf, KEY_QUERY_VALUE);
        }

        if (Missing(status))
        {
            return ERROR_SUCCESS;
        }

        if (status)
        {
            return status;
        }

        exists = true;
        FILETIME when = {};
        DWORD children = 0, count = 0;
        status = RegQueryInfoKeyW(key.handle, nullptr, nullptr, nullptr, &children, nullptr, nullptr,
                                  &count, nullptr, nullptr, nullptr, &when);
        if (status)
        {
            return status;
        }

        stamp = (static_cast<ULONGLONG>(when.dwHighDateTime) << 32) | when.dwLowDateTime;
        if (children || count != VoicemailEvent::ValueCount)
        {
            return ERROR_SUCCESS;
        }

        for (const auto& entry : VoicemailEvent::Values)
        {
            //
            // Compare raw REG_SZ bytes including the terminator. Do not repair
            // malformed strings or expand a different type during inspection.
            //
            BYTE buffer[sizeof(L"CallingEvent")] = {};
            DWORD type = 0, bytes = sizeof(buffer);
            status = RegQueryValueExW(key.handle, entry.Name, nullptr, &type, buffer, &bytes);
            if (Missing(status) || status == ERROR_MORE_DATA)
            {
                return ERROR_SUCCESS;
            }

            if (status)
            {
                return status;
            }

            if (type != entry.Type || bytes != entry.Bytes() || memcmp(buffer, entry.Data(), bytes))
            {
                return ERROR_SUCCESS;
            }
        }

        matches = true;
        return ERROR_SUCCESS;
    }

    DWORD Create() override
    {
        Key parent, key;
        LSTATUS status = Open(parent, HKEY_LOCAL_MACHINE, Parent, KEY_CREATE_SUB_KEY);
        if (status)
        {
            return status;
        }

        DWORD disposition = 0;
        status = RegCreateKeyTransactedW(parent.handle, Leaf, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                                         &key.handle, &disposition, m_transaction, nullptr);
        if (status)
        {
            return status;
        }

        if (disposition != REG_CREATED_NEW_KEY)
        {
            return ERROR_ALREADY_EXISTS;
        }

        for (const auto& entry : VoicemailEvent::Values)
        {
            status = RegSetValueExW(key.handle, entry.Name, 0, entry.Type, entry.Data(), entry.Bytes());
            if (status)
            {
                return status;
            }
        }

        return ERROR_SUCCESS;
    }

    DWORD Drop() override
    {
        Key parent;
        LSTATUS status = Open(parent, HKEY_LOCAL_MACHINE, Parent, KEY_ENUMERATE_SUB_KEYS);
        if (status)
        {
            return status;
        }

        return RegDeleteKeyTransactedW(parent.handle, Leaf, KEY_WOW64_64KEY, 0, m_transaction, nullptr);
    }
};

//
// Commit the registry changes and the ownership record together.
//
DWORD Apply(DWORD (*plan)(VoicemailEvent::Storage&))
{
    HANDLE transaction = CreateTransaction(nullptr, nullptr, 0, 0, 0, 0, nullptr);
    if (transaction == INVALID_HANDLE_VALUE)
    {
        return Report(GetLastError(), L"VoicemailEvent");
    }

    WindowsStorage storage(transaction);
    DWORD result = plan(storage);

    if (!result && !CommitTransaction(transaction))
    {
        result = GetLastError();
    }

    if (result)
    {
        RollbackTransaction(transaction);
    }

    CloseHandle(transaction);
    return result ? Report(result, L"VoicemailEvent") : ERROR_SUCCESS;
}

DWORD Install(const std::wstring&, const std::wstring&)
{
    return Apply(VoicemailEvent::Install);
}

DWORD Remove(const std::wstring&)
{
    return Apply(VoicemailEvent::Remove);
}

void Forget()
{
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup =
    {
        L"VoicemailEventSetup", L"SWC\\VID_MSHW&PID_0001&SID_0026",
        25164, Install, Remove, Forget, nullptr
    };

    return RunPackageSetup(setup, count, arguments);
}
