/*++

Module Name:

    PackageSetup.h

Abstract:

    What the setup programs of the packages have in common.

    They register what an INF cannot, because the keys belong to TrustedInstaller. The INF has PnP run them (AddSoftware) when
    the package is installed. There is nothing like that for the removal of a package, so the setup leaves a task behind that
    looks whether the package is still there, whenever PnP changed a device and when Windows starts. If it is gone, the task
    undoes everything, itself included. After an update of Windows the task runs the setup once more.

    <setup>.exe             register
    <setup>.exe /remove     undo it
    <setup>.exe /check      what the task runs: undo it if the package is gone, repeat it if Windows was updated

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#pragma once

#include <windows.h>
#include <string>

struct PackageSetup
{
    PCWSTR Name;       // of the program, the task and the entries in the event log
    PCWSTR HardwareId; // in the INF
    ULONG FirstBuild;

    //
    // source: folder of this program. target: "...\Program Files\Cell Manager\". Both end with a backslash.
    //
    // Install can run again without anything having changed.
    //
    DWORD (*Install)(const std::wstring& source, const std::wstring& target);
    DWORD (*Remove)(const std::wstring& target);

    //
    // The package is gone. What its INF left behind in the registry, PnP does not remove that.
    //
    void (*Forget)();

    //
    // What every user needs in the registry of their own. Has to be repeatable. The task runs it when Windows starts and
    // whenever somebody signs in. Install does it for those who are signed in already.
    //
    DWORD (*PrepareUsers)();
};

int RunPackageSetup(const PackageSetup& setup, int count, wchar_t **arguments);

//
// Shows an error, and writes it to the event log. Returns it.
//
DWORD Report(DWORD error, const std::wstring& what);
void Tell(const std::wstring& text);

//
// Files that a program may have open. A file in use moves out of the way and goes with the next start of Windows.
//
DWORD ReplaceFileInUse(const std::wstring& source, const std::wstring& target);
DWORD DeleteFileInUse(const std::wstring& path);
bool FileExists(const std::wstring& path);

//
// A key below HKEY_LOCAL_MACHINE, opened with the backup and restore privileges instead of its permissions.
//
class PrivilegedKey
{
public:
    explicit PrivilegedKey(const std::wstring& path);
    ~PrivilegedKey();
    PrivilegedKey(const PrivilegedKey&) = delete;
    PrivilegedKey& operator=(const PrivilegedKey&) = delete;

    DWORD Error() const { return m_error; }
    HKEY Get() const { return m_key; }

    bool SetText(PCWSTR name, const std::wstring& value, DWORD type = REG_SZ) const;
    bool SetNumber(PCWSTR name, DWORD value) const;
    bool SetLongNumber(PCWSTR name, ULONGLONG value) const;
    bool Set(PCWSTR name, DWORD type, const void *data, size_t size) const;

private:
    const std::wstring m_path;
    HKEY m_key = nullptr;
    DWORD m_error;
};

bool KeyExists(const std::wstring& path);
std::wstring ReadText(const std::wstring& path, PCWSTR name);
DWORD DeleteKeyTree(const std::wstring& path);
