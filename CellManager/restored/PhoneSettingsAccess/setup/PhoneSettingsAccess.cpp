/*++

Module Name:

    PhoneSettingsAccess.cpp

Abstract:

    Lets the phone settings app change the phone settings, and undoes it.

    On phones Windows gave the interactive user these keys (Microsoft-Windows-Telephony-PhoneServiceExt-Mobile and
    Microsoft-Windows-Telephony-MessagingEx-SMS). On PCs only administrators may even read those of the phone service.

    The settings app runs in an app container. There Windows asks twice: the user has to be allowed, and the app as well. The app
    is allowed by a capability, as Windows does it for WcmSvc\CellularFailover. Only apps that declare cellularDeviceControl
    get in, not all of them.

    Phones opened all of SOFTWARE\Microsoft\Phone\Settings and \Service. Here it is only the keys that the settings use and not
    what is below them: the phone service loads the classes that are registered there. Nobody gets to change permissions.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "PackageSetup.h"
#include <aclapi.h>
#include <sddl.h>
#include <vector>
#pragma comment(lib, "advapi32.lib")

namespace
{
struct SettingsKey
{
    PCWSTR Path;
    DWORD Rights;
    DWORD Inheritance;
};

const DWORD ChangeValues = KEY_READ | KEY_SET_VALUE;
const DWORD AddKeys = KEY_READ | KEY_WRITE; // one key per SIM or network below it

const SettingsKey Keys[] = {
    {L"SOFTWARE\\Microsoft\\Phone\\Settings", ChangeValues, NO_INHERITANCE},
    {L"SOFTWARE\\Microsoft\\Phone\\Service\\PhoneProvider", ChangeValues, NO_INHERITANCE},
    {L"SOFTWARE\\Microsoft\\Phone\\Service\\CellularProvider", ChangeValues, NO_INHERITANCE},
    {L"SOFTWARE\\Microsoft\\Phone\\PerSIMSettings", AddKeys, CONTAINER_INHERIT_ACE},
    {L"SOFTWARE\\Microsoft\\Messaging\\PerSimSettings", AddKeys, CONTAINER_INHERIT_ACE},
    {L"SOFTWARE\\Microsoft\\WcmSvc\\Tethering", ChangeValues, NO_INHERITANCE},
};

//
// The same below the key of a user: backup of call history and favorites; live tile and preferences of the networks
//
const SettingsKey UserKeys[] = {
    {L"Software\\Microsoft\\Phone\\Settings", ChangeValues, NO_INHERITANCE},
    {L"Software\\Microsoft\\Windows\\CurrentVersion\\Control Panel\\Settings\\Network", AddKeys, CONTAINER_INHERIT_ACE},
};

//
// What was changed: path = these bits. For the key of a user the path starts with the SID.
//
const WCHAR SavedKey[] = L"SOFTWARE\\CellManager\\PhoneSettingsAccess";
const DWORD UserAdded = 1;
const DWORD KeyCreated = 2;
const DWORD AppAdded = 4;

struct Sid
{
    PSID Value = nullptr;

    explicit Sid(PCWSTR text) { ConvertStringSidToSidW(text, &Value); }
    ~Sid() { LocalFree(Value); }
    Sid(const Sid&) = delete;
    Sid& operator=(const Sid&) = delete;
};

struct Trustee
{
    const Sid Id;
    const DWORD Bit;

    Trustee(PCWSTR sid, DWORD bit) : Id(sid), Bit(bit) {}
};

const Trustee Trustees[] = {
    {L"S-1-5-4", UserAdded}, // whoever is signed in here
    {L"S-1-15-3-1024-3523901360-1745872541-794127107-675934034-1867954868-1951917511-1111796624-2052600462", AppAdded}, // capability cellularDeviceControl
};

bool IsFor(const ACE_HEADER *header, PSID trustee, const SettingsKey& entry)
{
    const auto ace = reinterpret_cast<const ACCESS_ALLOWED_ACE *>(header);
    return (header->AceType == ACCESS_ALLOWED_ACE_TYPE) && EqualSid(const_cast<DWORD *>(&ace->SidStart), trustee) &&
           ((header->AceFlags & INHERIT_ONLY_ACE) == 0) &&
           ((header->AceFlags & entry.Inheritance) == entry.Inheritance) && ((ace->Mask & entry.Rights) == entry.Rights);
}

//
// Index of the entry with the rights, or -1. exact: the one that Allow added, not one of Windows.
//
int FindEntry(PACL list, PSID trustee, const SettingsKey& entry, bool exact)
{
    for (WORD i = 0; (list != nullptr) && (i < list->AceCount); i++)
    {
        ACE_HEADER *header;
        if (GetAce(list, i, reinterpret_cast<void **>(&header)) && IsFor(header, trustee, entry) &&
            (!exact || ((header->AceFlags == entry.Inheritance) &&
                        (reinterpret_cast<ACCESS_ALLOWED_ACE *>(header)->Mask == entry.Rights))))
        {
            return i;
        }
    }
    return -1;
}

DWORD ReadList(HKEY key, PACL *list, PSECURITY_DESCRIPTOR *descriptor)
{
    return GetSecurityInfo(key, SE_REGISTRY_KEY, DACL_SECURITY_INFORMATION, nullptr, nullptr, list, nullptr, descriptor);
}

DWORD WriteList(HKEY key, PACL list)
{
    return SetSecurityInfo(key, SE_REGISTRY_KEY, DACL_SECURITY_INFORMATION, nullptr, nullptr, list, nullptr);
}

//
// Adds the entry. added: false if there are the rights already.
//
DWORD Allow(HKEY key, PSID trustee, const SettingsKey& entry, bool *added)
{
    *added = false;
    PACL list;
    PSECURITY_DESCRIPTOR descriptor;
    DWORD error = ReadList(key, &list, &descriptor);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    if ((list != nullptr) && (FindEntry(list, trustee, entry, false) < 0)) // without a list, everybody may do everything
    {
        EXPLICIT_ACCESSW access = {entry.Rights, GRANT_ACCESS, entry.Inheritance};
        BuildTrusteeWithSidW(&access.Trustee, trustee);
        PACL extended;
        error = SetEntriesInAclW(1, &access, list, &extended);
        if (error == ERROR_SUCCESS)
        {
            error = WriteList(key, extended);
            *added = (error == ERROR_SUCCESS);
            LocalFree(extended);
        }
    }
    LocalFree(descriptor);
    return error;
}

DWORD Withdraw(HKEY key, PSID trustee, const SettingsKey& entry)
{
    PACL list;
    PSECURITY_DESCRIPTOR descriptor;
    DWORD error = ReadList(key, &list, &descriptor);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    const int index = FindEntry(list, trustee, entry, true);
    if (index >= 0)
    {
        error = DeleteAce(list, index) ? WriteList(key, list) : GetLastError();
    }
    LocalFree(descriptor);
    return error;
}

bool IsEmpty(HKEY key)
{
    DWORD keys;
    DWORD values;
    return (RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &keys, nullptr, nullptr, &values, nullptr, nullptr, nullptr,
                             nullptr) == ERROR_SUCCESS) &&
           (keys == 0) && (values == 0);
}

DWORD ReadSaved(const std::wstring& path)
{
    DWORD state = 0;
    DWORD size = sizeof(state);
    RegGetValueW(HKEY_LOCAL_MACHINE, SavedKey, path.c_str(), RRF_RT_REG_DWORD, nullptr, &state, &size);
    return state;
}

//
// SYSTEM has full access to all of these keys. prefix: of the saved path. A user is allowed to everything there already.
//
DWORD Open(HKEY root, const std::wstring& prefix, const SettingsKey& entry)
{
    HKEY key;
    DWORD disposition;
    const std::wstring path = prefix + entry.Path;
    DWORD error = RegCreateKeyExW(root, path.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, READ_CONTROL | WRITE_DAC, nullptr,
                                  &key, &disposition);
    if (error != ERROR_SUCCESS)
    {
        return Report(error, path);
    }
    DWORD now = (disposition == REG_CREATED_NEW_KEY) ? KeyCreated : 0;
    for (const Trustee& trustee : Trustees)
    {
        if ((trustee.Bit == UserAdded) && !prefix.empty())
        {
            continue;
        }
        bool added = false;
        error = Allow(key, trustee.Id.Value, entry, &added);
        now |= added ? trustee.Bit : 0;
        if (error != ERROR_SUCCESS)
        {
            break;
        }
    }
    RegCloseKey(key);

    //
    // The setup runs again after updates. What the first run noted stays.
    //
    const DWORD before = ReadSaved(path);
    if (((before | now) != before) && !PrivilegedKey(SavedKey).SetNumber(path.c_str(), before | now) &&
        (error == ERROR_SUCCESS))
    {
        error = ERROR_ACCESS_DENIED;
    }
    return Report(error, path);
}

DWORD Close(HKEY root, const std::wstring& prefix, const SettingsKey& entry)
{
    const std::wstring path = prefix + entry.Path;
    const DWORD state = ReadSaved(path);
    if (state == 0)
    {
        return ERROR_SUCCESS;
    }
    HKEY key;
    DWORD error = RegOpenKeyExW(root, path.c_str(), 0, READ_CONTROL | WRITE_DAC | KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND)
    {
        return ERROR_SUCCESS;
    }
    bool empty = false;
    if (error == ERROR_SUCCESS)
    {
        for (const Trustee& trustee : Trustees)
        {
            if ((error == ERROR_SUCCESS) && ((state & trustee.Bit) != 0))
            {
                error = Withdraw(key, trustee.Id.Value, entry);
            }
        }
        empty = IsEmpty(key);
        RegCloseKey(key);
    }
    if ((error == ERROR_SUCCESS) && ((state & KeyCreated) != 0) && empty) // settings that somebody made stay
    {
        RegDeleteKeyExW(root, path.c_str(), 0, 0);
    }
    return Report(error, path);
}

//
// The people whose registry is loaded: local, domain and Entra accounts, without the "_Classes" next to each
//
std::vector<std::wstring> FindUsers()
{
    std::vector<std::wstring> users;
    WCHAR name[256];
    for (DWORD i = 0;; i++)
    {
        DWORD length = ARRAYSIZE(name);
        if (RegEnumKeyExW(HKEY_USERS, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
        {
            return users;
        }
        if (((wcsncmp(name, L"S-1-5-21-", 9) == 0) || (wcsncmp(name, L"S-1-12-1-", 9) == 0)) && (wcschr(name, L'_') == nullptr))
        {
            users.push_back(name);
        }
    }
}

DWORD ForUsers(DWORD (*change)(HKEY root, const std::wstring& prefix, const SettingsKey& entry))
{
    DWORD error = ERROR_SUCCESS;
    for (const std::wstring& user : FindUsers())
    {
        for (const SettingsKey& entry : UserKeys)
        {
            const DWORD result = change(HKEY_USERS, user + L"\\", entry);
            error = (error == ERROR_SUCCESS) ? result : error; // one user doesn't keep the others from it
        }
    }
    return error;
}

DWORD PrepareUsers()
{
    return ForUsers(Open);
}

DWORD Install(const std::wstring&, const std::wstring&)
{
    const PrivilegedKey saved(SavedKey);
    if (saved.Error() != ERROR_SUCCESS)
    {
        return saved.Error();
    }
    for (const SettingsKey& entry : Keys)
    {
        const DWORD error = Open(HKEY_LOCAL_MACHINE, L"", entry);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
    }
    return PrepareUsers();
}

//
// The registry of somebody who is not signed in can't be reached. There the entry for the capability stays, which means
// nothing without an app that has it.
//
DWORD Remove(const std::wstring&)
{
    if (!KeyExists(SavedKey))
    {
        return ERROR_SUCCESS;
    }
    for (const SettingsKey& entry : Keys)
    {
        const DWORD error = Close(HKEY_LOCAL_MACHINE, L"", entry);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
    }
    const DWORD error = ForUsers(Close);
    return (error != ERROR_SUCCESS) ? error : DeleteKeyTree(SavedKey);
}

void Forget()
{
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup = {L"PhoneSettingsAccess", L"SWC\\VID_MSHW&PID_0001&SID_0020", 0, Install, Remove, Forget, PrepareUsers};
    return RunPackageSetup(setup, count, arguments);
}
