/*++

Module Name:

    PackageSetup.cpp

Abstract:

    See PackageSetup.h.

    The service that runs the program for PnP (DsmSvc) has neither the backup nor the restore privilege and passes that on. So
    the program runs itself once more then, as a temporary service (/service), which has them.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "PackageSetup.h"
#include <comdef.h>
#include <initguid.h>
#include <devpkey.h>
#include <setupapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <stdio.h>
#include <taskschd.h>
#include <vector>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "taskschd.lib")

_COM_SMARTPTR_TYPEDEF(ITaskService, __uuidof(ITaskService));
_COM_SMARTPTR_TYPEDEF(ITaskFolder, __uuidof(ITaskFolder));
_COM_SMARTPTR_TYPEDEF(IRegisteredTask, __uuidof(IRegisteredTask));

namespace
{
const WCHAR TaskFolder[] = L"\\Cell Manager";
const WCHAR StateKeyBase[] = L"SOFTWARE\\CellManager\\Setup\\"; // + Name. Source: the program in the driver store
                                                             // Windows: the version it was last set up for

//
// Here PnP notes the version of the setup it ran last, below the name after AddSoftware in the INF: "CellManager-" + Name.
//
const WCHAR SoftwareKeyBase[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\DeviceSetup\\DeviceSoftware\\CellManager-";
const DWORD ServiceTimeout = 120 * 1000;

enum class Action
{
    Install,
    Remove,
    Check
};
const PCWSTR ActionNames[] = {L"/install", L"/remove", L"/check"};

const PackageSetup *g_setup;
Action g_action;
std::wstring g_program; // path of this program
WCHAR g_serviceName[80];

std::wstring StateKey()
{
    return std::wstring(StateKeyBase) + g_setup->Name;
}

DWORD EnablePrivileges()
{
    HANDLE token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token))
    {
        return GetLastError();
    }
    DWORD error = ERROR_SUCCESS;
    for (PCWSTR name : {SE_BACKUP_NAME, SE_RESTORE_NAME})
    {
        TOKEN_PRIVILEGES privileges = {1};
        privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        if (!LookupPrivilegeValueW(nullptr, name, &privileges.Privileges[0].Luid) ||
            !AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr) ||
            (GetLastError() != ERROR_SUCCESS)) // ERROR_NOT_ALL_ASSIGNED comes with success
        {
            error = GetLastError();
            break;
        }
    }
    CloseHandle(token);
    return error;
}

ULONG GetBuildNumber()
{
    const auto rtlGetVersion = reinterpret_cast<LONG(WINAPI *)(OSVERSIONINFOW *)>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW version = {sizeof(version)};
    return ((rtlGetVersion != nullptr) && (rtlGetVersion(&version) == 0)) ? version.dwBuildNumber : 0;
}

//
// Changes with every update, also with the monthly ones.
//
std::wstring GetWindowsVersion()
{
    DWORD revision = 0;
    DWORD size = sizeof(revision);
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, nullptr,
                 &revision, &size);
    return std::to_wstring(GetBuildNumber()) + L"." + std::to_wstring(revision);
}

//
// Package
//

//
// Whether a device has the driver of this package, connected or not. If that cannot be found out, it counts as one.
//
bool HasDevice()
{
    const HDEVINFO devices = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES);
    if (devices == INVALID_HANDLE_VALUE)
    {
        return true;
    }
    bool found = false;
    SP_DEVINFO_DATA device = {sizeof(device)};
    DWORD index = 0;
    for (; !found && SetupDiEnumDeviceInfo(devices, index, &device); index++)
    {
        WCHAR ids[2048] = {}; // stays terminated twice
        if (!SetupDiGetDeviceRegistryPropertyW(devices, &device, SPDRP_HARDWAREID, nullptr, reinterpret_cast<BYTE *>(ids),
                                               sizeof(ids) - 2 * sizeof(WCHAR), nullptr))
        {
            continue;
        }
        for (PCWSTR id = ids; !found && (*id != L'\0'); id += wcslen(id) + 1)
        {
            DEVPROPTYPE type;
            WCHAR inf[MAX_PATH];
            found = (_wcsicmp(id, g_setup->HardwareId) == 0) &&
                    SetupDiGetDevicePropertyW(devices, &device, &DEVPKEY_Device_DriverInfPath, &type,
                                              reinterpret_cast<BYTE *>(inf), sizeof(inf), nullptr, 0);
        }
    }
    if (!found && (GetLastError() != ERROR_NO_MORE_ITEMS))
    {
        found = true;
    }
    SetupDiDestroyDeviceInfoList(devices);
    return found;
}

//
// A device can be away for a while, for example during an update of Windows. The files in the driver store only go with the
// package.
//
bool IsPackageGone()
{
    const std::wstring source = ReadText(StateKey(), L"Source");
    return !source.empty() && !FileExists(source) && !HasDevice();
}

//
// Task
//

HRESULT OpenTaskFolder(bool create, ITaskFolderPtr& folder, ITaskFolderPtr& root)
{
    ITaskServicePtr service;
    HRESULT hr = service.CreateInstance(__uuidof(TaskScheduler), nullptr, CLSCTX_INPROC_SERVER);
    if (SUCCEEDED(hr))
    {
        hr = service->Connect(_variant_t(), _variant_t(), _variant_t(), _variant_t());
    }
    if (SUCCEEDED(hr))
    {
        hr = service->GetFolder(_bstr_t(L"\\"), &root);
    }
    if (SUCCEEDED(hr))
    {
        hr = service->GetFolder(_bstr_t(TaskFolder), &folder);
        if (FAILED(hr) && create)
        {
            hr = root->CreateFolder(_bstr_t(TaskFolder), _variant_t(), &folder);
        }
    }
    return hr;
}

//
// Events 400 and 420 of Kernel-PnP: a device was configured, a device was deleted. PnP has a minute to finish.
//
std::wstring TaskXml(const std::wstring& program)
{
    return L"<Task xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\" version=\"1.2\">"
           L"<RegistrationInfo><Description>Undoes the setup when the driver package is gone, repeats it after an update of Windows.</Description></RegistrationInfo>"
           L"<Triggers><BootTrigger><Enabled>true</Enabled><Delay>PT2M</Delay></BootTrigger>"
           L"<EventTrigger><Enabled>true</Enabled><Subscription>&lt;QueryList&gt;&lt;Query Id=\"0\" "
           L"Path=\"Microsoft-Windows-Kernel-PnP/Configuration\"&gt;&lt;Select "
           L"Path=\"Microsoft-Windows-Kernel-PnP/Configuration\"&gt;*[System[(EventID=400 or "
           L"EventID=420)]]&lt;/Select&gt;&lt;/Query&gt;&lt;/QueryList&gt;</Subscription><Delay>PT1M</Delay></EventTrigger>" +
           std::wstring((g_setup->PrepareUsers != nullptr) ? L"<LogonTrigger><Enabled>true</Enabled></LogonTrigger>" : L"") +
           L"</Triggers><Principals><Principal id=\"System\"><UserId>S-1-5-18</UserId><RunLevel>HighestAvailable</RunLevel>"
           L"</Principal></Principals><Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
           L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
           L"<StartWhenAvailable>true</StartWhenAvailable><Hidden>true</Hidden><ExecutionTimeLimit>PT10M</ExecutionTimeLimit>"
           L"</Settings><Actions Context=\"System\"><Exec><Command>\"" +
           program + L"\"</Command><Arguments>/check</Arguments></Exec></Actions></Task>";
}

HRESULT AddTask(const std::wstring& program)
{
    ITaskFolderPtr folder;
    ITaskFolderPtr root;
    HRESULT hr = OpenTaskFolder(true, folder, root);
    if (SUCCEEDED(hr))
    {
        IRegisteredTaskPtr task;
        hr = folder->RegisterTask(_bstr_t(g_setup->Name), _bstr_t(TaskXml(program).c_str()), TASK_CREATE_OR_UPDATE,
                                  _variant_t(L"S-1-5-18"), _variant_t(), TASK_LOGON_SERVICE_ACCOUNT, _variant_t(), &task);
    }
    return hr;
}

void RemoveTask()
{
    ITaskFolderPtr folder;
    ITaskFolderPtr root;
    if (SUCCEEDED(OpenTaskFolder(false, folder, root)))
    {
        folder->DeleteTask(_bstr_t(g_setup->Name), 0);
        folder = nullptr;
        root->DeleteFolder(_bstr_t(TaskFolder), 0); // fails if the task of another package is in it
    }
}

DWORD InComApartment(HRESULT (*work)(const std::wstring&), const std::wstring& argument)
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr))
    {
        hr = work(argument);
        CoUninitialize();
    }
    return SUCCEEDED(hr) ? ERROR_SUCCESS : static_cast<DWORD>(hr);
}

//
// Actions
//

std::wstring CopyName(const std::wstring& target)
{
    return target + g_setup->Name + L".exe";
}

DWORD Install(const std::wstring& target)
{
    const std::wstring source(g_program, 0, g_program.rfind(L'\\') + 1);
    DWORD error = g_setup->Install(source, target);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    //
    // Started by hand and without the package, nobody has to watch.
    //
    if (HasDevice())
    {
        const std::wstring copy = CopyName(target);
        const int created = SHCreateDirectoryExW(nullptr, target.c_str(), nullptr);
        if ((created != ERROR_SUCCESS) && (created != ERROR_ALREADY_EXISTS))
        {
            return Report(created, target);
        }
        if (_wcsicmp(copy.c_str(), g_program.c_str()) != 0)
        {
            error = ReplaceFileInUse(g_program, copy);
            if (error != ERROR_SUCCESS)
            {
                return error;
            }
            if (!PrivilegedKey(StateKey()).SetText(L"Source", g_program))
            {
                return ERROR_ACCESS_DENIED;
            }
        }
        if (!PrivilegedKey(StateKey()).SetText(L"Windows", GetWindowsVersion()))
        {
            return ERROR_ACCESS_DENIED;
        }
        error = Report(InComApartment(AddTask, copy), L"task");
    }
    if (error == ERROR_SUCCESS)
    {
        Tell(L"Done. To undo this, run it again with /remove.");
    }
    return error;
}

//
// An update of Windows can put its own registry entries back. PnP does not run the setup again then, the task does.
//
DWORD Renew(const std::wstring& target)
{
    const std::wstring source = ReadText(StateKey(), L"Source");
    const std::wstring version = GetWindowsVersion();
    if (source.empty() || !FileExists(source) || (ReadText(StateKey(), L"Windows") == version) ||
        (GetBuildNumber() < g_setup->FirstBuild))
    {
        return ERROR_SUCCESS;
    }
    const DWORD error = g_setup->Install(source.substr(0, source.rfind(L'\\') + 1), target);
    if (error != ERROR_SUCCESS)
    {
        return error; // the task tries again
    }
    return PrivilegedKey(StateKey()).SetText(L"Windows", version) ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
}

DWORD Remove(const std::wstring& target)
{
    const DWORD error = g_setup->Remove(target);
    if (error != ERROR_SUCCESS)
    {
        return error; // the task tries again
    }
    InComApartment([](const std::wstring&) { RemoveTask(); return S_OK; }, std::wstring());
    if (KeyExists(StateKey()))
    {
        DeleteKeyTree(StateKey());
    }
    DeleteFileInUse(CopyName(target));
    RemoveDirectoryW(target.c_str()); // fails if there is something else in it
    Tell(L"Undone.");
    return ERROR_SUCCESS;
}

DWORD Run(Action action)
{
    PWSTR programs = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &programs)))
    {
        return Report(ERROR_PATH_NOT_FOUND, L"");
    }
    const std::wstring target = std::wstring(programs) + L"\\Cell Manager\\";
    CoTaskMemFree(programs);

    //
    // PnP can install the package again while the task looks.
    //
    const HANDLE mutex = CreateMutexW(nullptr, FALSE, (std::wstring(L"Global\\") + g_setup->Name).c_str());
    if (mutex != nullptr)
    {
        WaitForSingleObject(mutex, ServiceTimeout);
    }
    DWORD error = ERROR_SUCCESS;
    switch (action)
    {
    case Action::Install:
        error = Install(target);
        break;
    case Action::Remove:
        error = Remove(target);
        break;
    case Action::Check:
        if (IsPackageGone())
        {
            error = Remove(target);
            if (error == ERROR_SUCCESS)
            {
                if (g_setup->Forget != nullptr)
                {
                    g_setup->Forget();
                }

                //
                // PnP keeps the version when the package goes. It would not run the setup when the same one comes back.
                //
                const std::wstring software = std::wstring(SoftwareKeyBase) + g_setup->Name;
                if (KeyExists(software))
                {
                    DeleteKeyTree(software);
                }
            }
        }
        else
        {
            error = Renew(target);
            if ((error == ERROR_SUCCESS) && (g_setup->PrepareUsers != nullptr) &&
                (GetBuildNumber() >= g_setup->FirstBuild))
            {
                error = g_setup->PrepareUsers();
            }
        }
        break;
    }
    if (mutex != nullptr)
    {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return error;
}

//
// As a service of its own
//

DWORD WINAPI ServiceControl(DWORD control, DWORD, void *, void *)
{
    return (control == SERVICE_CONTROL_INTERROGATE) ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED;
}

void WINAPI ServiceMain(DWORD, PWSTR *)
{
    const SERVICE_STATUS_HANDLE handle = RegisterServiceCtrlHandlerExW(g_serviceName, ServiceControl, nullptr);
    if (handle == nullptr)
    {
        return;
    }
    SERVICE_STATUS status = {SERVICE_WIN32_OWN_PROCESS, SERVICE_RUNNING};
    SetServiceStatus(handle, &status);
    status.dwWin32ExitCode = Report(EnablePrivileges(), L"privileges of the service");
    if (status.dwWin32ExitCode == ERROR_SUCCESS)
    {
        status.dwWin32ExitCode = Run(g_action);
    }
    status.dwCurrentState = SERVICE_STOPPED;
    SetServiceStatus(handle, &status);
}

DWORD RunAsService()
{
    const SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (manager == nullptr)
    {
        return Report(GetLastError(), L"Run this as administrator.");
    }
    const std::wstring command =
        L"\"" + g_program + L"\" " + ActionNames[static_cast<int>(g_action)] + L" /service";
    const DWORD access = SERVICE_START | SERVICE_QUERY_STATUS | SERVICE_CHANGE_CONFIG | DELETE;

    //
    // Without a list of privileges it gets all those of LocalSystem.
    //
    SC_HANDLE service =
        CreateServiceW(manager, g_serviceName, g_serviceName, access, SERVICE_WIN32_OWN_PROCESS, SERVICE_DEMAND_START,
                       SERVICE_ERROR_NORMAL, command.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    DWORD error = (service != nullptr) ? ERROR_SUCCESS : GetLastError();
    if (error == ERROR_SERVICE_EXISTS) // left behind by a run that was cut off
    {
        service = OpenServiceW(manager, g_serviceName, access);
        error = ((service != nullptr) &&
                 ChangeServiceConfigW(service, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, command.c_str(),
                                      nullptr, nullptr, nullptr, nullptr, nullptr, nullptr))
                    ? ERROR_SUCCESS
                    : GetLastError();
    }
    if ((error == ERROR_SUCCESS) && !StartServiceW(service, 0, nullptr))
    {
        error = GetLastError();
    }
    if (error == ERROR_SUCCESS)
    {
        error = ERROR_TIMEOUT;
        SERVICE_STATUS status = {};
        for (DWORD waited = 0; waited < ServiceTimeout; waited += 100, Sleep(100))
        {
            if (!QueryServiceStatus(service, &status))
            {
                error = GetLastError();
                break;
            }
            if (status.dwCurrentState == SERVICE_STOPPED)
            {
                error = status.dwWin32ExitCode;
                break;
            }
        }
    }
    if (service != nullptr)
    {
        DeleteService(service);
        CloseServiceHandle(service);
    }
    CloseServiceHandle(manager);
    return Report(error, L"as a service");
}
}

int RunPackageSetup(const PackageSetup& setup, int count, wchar_t **arguments)
{
    g_setup = &setup;
    swprintf_s(g_serviceName, L"CellManagerSetup-%ls", setup.Name);

    WCHAR path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if ((length == 0) || (length == ARRAYSIZE(path)))
    {
        return static_cast<int>(Report(ERROR_FILENAME_EXCED_RANGE, L""));
    }
    g_program = path;

    const bool service = (count == 3) && (_wcsicmp(arguments[2], L"/service") == 0);
    int action = 0;
    if (count >= 2)
    {
        while ((action < ARRAYSIZE(ActionNames)) && (_wcsicmp(arguments[1], ActionNames[action]) != 0))
        {
            action++;
        }
    }
    if ((action == ARRAYSIZE(ActionNames)) || ((count > 2) && !service))
    {
        wprintf(L"%ls [/remove]\n", setup.Name);
        return ERROR_BAD_ARGUMENTS;
    }
    g_action = static_cast<Action>(action);

    DWORD error;
    if (service)
    {
        const SERVICE_TABLE_ENTRYW table[] = {{g_serviceName, ServiceMain}, {}};
        return StartServiceCtrlDispatcherW(table) ? ERROR_SUCCESS : static_cast<int>(GetLastError());
    }
    if ((g_action == Action::Install) && (GetBuildNumber() < setup.FirstBuild))
    {
        Tell(L"This version of Windows does not need it.");
        error = ERROR_OLD_WIN_VERSION;
    }
    else
    {
        error = EnablePrivileges();
        error = (error == ERROR_NOT_ALL_ASSIGNED) ? RunAsService()
                : (error == ERROR_SUCCESS)        ? Run(g_action)
                                                  : Report(error, L"privileges");
    }

    //
    // Started from the desktop, the window would close at once. PnP and the task start it in session 0, where nobody can
    // press a key.
    //
    DWORD process;
    DWORD session = 0;
    if ((GetConsoleProcessList(&process, 1) == 1) && ProcessIdToSessionId(GetCurrentProcessId(), &session) && (session != 0))
    {
        wprintf(L"Press Enter to close this window.\n");
        getwchar();
    }
    return static_cast<int>(error);
}

//
// Messages
//

namespace
{
void WriteEventLog(WORD type, const std::wstring& text)
{
    const HANDLE log = RegisterEventSourceW(nullptr, g_setup->Name);
    if (log != nullptr)
    {
        PCWSTR strings[] = {text.c_str()};
        ReportEventW(log, type, 0, 1, nullptr, 1, 0, strings, nullptr);
        DeregisterEventSource(log);
    }
}
}

DWORD Report(DWORD error, const std::wstring& what)
{
    if (error != ERROR_SUCCESS)
    {
        WCHAR number[32];
        swprintf_s(number, (error < 0x10000) ? L"Error %lu: " : L"Error 0x%08lx: ", error);
        wprintf(L"%ls%ls\n", number, what.c_str());
        WriteEventLog(EVENTLOG_ERROR_TYPE, number + what);
    }
    return error;
}

void Tell(const std::wstring& text)
{
    wprintf(L"%ls\n", text.c_str());
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, text);
}

//
// Files
//

bool FileExists(const std::wstring& path)
{
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        return true;
    }
    const DWORD error = GetLastError();
    return (error != ERROR_FILE_NOT_FOUND) && (error != ERROR_PATH_NOT_FOUND);
}

DWORD DeleteFileInUse(const std::wstring& path)
{
    if (DeleteFileW(path.c_str()))
    {
        return ERROR_SUCCESS;
    }
    const DWORD error = GetLastError();
    if ((error == ERROR_FILE_NOT_FOUND) || (error == ERROR_PATH_NOT_FOUND))
    {
        return ERROR_SUCCESS;
    }

    //
    // Under another name, so that the next start does not delete a file that was installed again until then.
    //
    const std::wstring aside = path + L"." + std::to_wstring(GetTickCount64()) + L".old";
    if (!MoveFileExW(path.c_str(), aside.c_str(), 0))
    {
        return Report(GetLastError(), path);
    }
    MoveFileExW(aside.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return ERROR_SUCCESS;
}

DWORD ReplaceFileInUse(const std::wstring& source, const std::wstring& target)
{
    if (CopyFileW(source.c_str(), target.c_str(), FALSE))
    {
        return ERROR_SUCCESS;
    }
    const DWORD error = DeleteFileInUse(target);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    return CopyFileW(source.c_str(), target.c_str(), FALSE) ? ERROR_SUCCESS : Report(GetLastError(), target);
}

//
// Registry
//

PrivilegedKey::PrivilegedKey(const std::wstring& path) : m_path(path)
{
    //
    // With this option the privileges count, not the access that is asked for.
    //
    m_error = Report(RegCreateKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, nullptr, REG_OPTION_BACKUP_RESTORE,
                                     KEY_READ | KEY_WRITE | DELETE, nullptr, &m_key, nullptr),
                     path);
    if (m_error != ERROR_SUCCESS)
    {
        m_key = nullptr;
    }
}

PrivilegedKey::~PrivilegedKey()
{
    if (m_key != nullptr)
    {
        RegCloseKey(m_key);
    }
}

bool PrivilegedKey::Set(PCWSTR name, DWORD type, const void *data, size_t size) const
{
    return (m_key != nullptr) && (Report(RegSetValueExW(m_key, name, 0, type, static_cast<const BYTE *>(data),
                                                        static_cast<DWORD>(size)),
                                         m_path) == ERROR_SUCCESS);
}

bool PrivilegedKey::SetText(PCWSTR name, const std::wstring& value, DWORD type) const
{
    return Set(name, type, value.c_str(), (value.size() + 1) * sizeof(WCHAR));
}

bool PrivilegedKey::SetNumber(PCWSTR name, DWORD value) const
{
    return Set(name, REG_DWORD, &value, sizeof(value));
}

bool PrivilegedKey::SetLongNumber(PCWSTR name, ULONGLONG value) const
{
    return Set(name, REG_QWORD, &value, sizeof(value));
}

bool KeyExists(const std::wstring& path)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    {
        return false;
    }
    RegCloseKey(key);
    return true;
}

std::wstring ReadText(const std::wstring& path, PCWSTR name)
{
    WCHAR text[1024];
    DWORD size = sizeof(text);
    return (RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, text,
                         &size) == ERROR_SUCCESS)
               ? text
               : L"";
}

//
// RegDeleteTree opens the keys below without the privileges, and fails.
//
DWORD DeleteKeyTree(const std::wstring& path)
{
    const PrivilegedKey key(path);
    if (key.Get() == nullptr)
    {
        return key.Error();
    }
    std::vector<std::wstring> names;
    WCHAR name[256];
    DWORD length = ARRAYSIZE(name);
    for (DWORD i = 0; RegEnumKeyExW(key.Get(), i, name, &length, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++)
    {
        names.push_back(name);
        length = ARRAYSIZE(name);
    }
    for (const std::wstring& below : names)
    {
        const DWORD error = DeleteKeyTree(path + L"\\" + below);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
    }
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto ntDeleteKey = reinterpret_cast<LONG(WINAPI *)(HANDLE)>(GetProcAddress(ntdll, "NtDeleteKey"));
    const auto toDosError = reinterpret_cast<ULONG(WINAPI *)(LONG)>(GetProcAddress(ntdll, "RtlNtStatusToDosError"));
    return Report(toDosError(ntDeleteKey(key.Get())), path);
}
