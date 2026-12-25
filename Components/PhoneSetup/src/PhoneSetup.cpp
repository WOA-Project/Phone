/*++

Module Name:

    PhoneSetup.cpp

Abstract:

    Registers what the INF files of the phone driver packages cannot. Even SYSTEM may only read
    these keys, and an INF does not use the restore privilege. A refused key there would stop the
    installation of the whole package.

    rcs           The RCS service of build 18362: its Windows Runtime server and classes, its
                  firewall rules, its two folders and the permissions on them and on its keys, and
                  the task that renews the token of the operator. As in the manifest
                  Microsoft-Internal-MobileConnectivity-ImsSvc; only the folder of the DLLs differs
    provisioning  The parts of the device management tree that CspIms.dll answers for: the IMS and
                  VoLTE settings of an operator
    messaging     The app that the alerts of the SMS service belong to, and the provisioning
                  document of MMS
    voicemail     How the event broker treats the event for new voicemail, which Windows still has
                  but no longer describes
    callerid      CallerIdManager.dll in place of the class in PhoneOm.dll that does nothing any
                  more, for ARM64 and x64 apps and for x86 apps

    The INF has PnP run this as SYSTEM (AddSoftware), once for each SoftwareVersion. The service
    that does it (DsmSvc) has neither the backup nor the restore privilege and passes that on,
    so this then runs itself as a temporary service (/service), which has them.
    PhoneSetup.exe <part>            register
    PhoneSetup.exe <part> /remove    undo it. The folders stay.
    PhoneSetup.exe <part> /test <registry path below HKCU> <folder> [/remove]   writes there
      instead; the task is checked but not registered

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <sddl.h>
#include <aclapi.h>
#include <taskschd.h>
#include <comdef.h>
#include <shlobj.h>
#include <stdio.h>
#include <string>
#include <vector>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "taskschd.lib")

_COM_SMARTPTR_TYPEDEF(ITaskService,
                      __uuidof(ITaskService));
_COM_SMARTPTR_TYPEDEF(ITaskFolder,
                      __uuidof(ITaskFolder));
_COM_SMARTPTR_TYPEDEF(IRegisteredTask,
                      __uuidof(IRegisteredTask));

namespace
{
enum Part
{
    PartRcs,
    PartProvisioning,
    PartMessaging,
    PartVoicemail,
    PartCallerId,
    PartNone
};

const wchar_t *const partNames[] = {L"rcs", L"provisioning", L"messaging", L"voicemail",
                                    L"callerid"};

Part g_part;
HKEY g_root = HKEY_LOCAL_MACHINE;
std::wstring g_prefix, g_folder; // g_prefix: of the test, empty else
DWORD g_failed;                  // the first error

bool
Check(DWORD error,
      const std::wstring &what)
{
    if (!error)
    {
        return true;
    }
    if (!g_failed)
    {
        g_failed = error;
    }
    const std::wstring text = std::to_wstring(error) + L" " + what;
    printf("%ls\n", text.c_str());
    const WCHAR *line = text.c_str();
    if (HANDLE source = g_prefix.empty() ? RegisterEventSourceW(nullptr, L"PhoneSetup") : nullptr)
    {
        ReportEventW(source, EVENTLOG_ERROR_TYPE, 0, 1, nullptr, 1, 0, &line, nullptr);
        DeregisterEventSource(source);
    }
    return false;
}

DWORD
EnablePrivileges()
{
    HANDLE token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token))
    {
        return GetLastError();
    }
    DWORD error = 0;
    for (const wchar_t *name : {SE_BACKUP_NAME, SE_RESTORE_NAME})
    {
        TOKEN_PRIVILEGES privilege = {1, {{{}, SE_PRIVILEGE_ENABLED}}};
        LookupPrivilegeValueW(nullptr, name, &privilege.Privileges[0].Luid);
        AdjustTokenPrivileges(token, FALSE, &privilege, 0, nullptr, nullptr);
        if (!error)
        {
            error = GetLastError(); // ERROR_NOT_ALL_ASSIGNED comes with success
        }
    }
    CloseHandle(token);
    return error;
}

//
// Registry
//

class Key
{
  public:
    explicit Key(const std::wstring &path) : m_path(g_prefix + path)
    {
        //
        // With this option the privileges count instead of the permissions of the key.
        //
        Check(RegCreateKeyExW(g_root, m_path.c_str(), 0, nullptr,
                              g_prefix.empty() ? REG_OPTION_BACKUP_RESTORE : 0, KEY_WRITE, nullptr,
                              &m_key, nullptr),
              m_path);
    }

    ~Key()
    {
        if (m_key)
        {
            RegCloseKey(m_key);
        }
    }

    Key(const Key &) = delete;

    void
    Set(const wchar_t *name,
        DWORD value)
    {
        Set(name, REG_DWORD, &value, sizeof(value));
    }

    void
    Set(const wchar_t *name,
        const std::wstring &value)
    {
        Set(name, REG_SZ, value.c_str(), (value.size() + 1) * sizeof(WCHAR));
    }

    void
    Set(const wchar_t *name,
        DWORD type,
        const void *data,
        size_t size)
    {
        if (m_key)
        {
            Check(RegSetValueExW(m_key, name, 0, type, static_cast<const BYTE *>(data),
                                 static_cast<DWORD>(size)),
                  m_path + L" " + name);
        }
    }

  private:
    std::wstring m_path;
    HKEY m_key = nullptr;
};

const wchar_t serverKey[] = L"SOFTWARE\\Microsoft\\WindowsRuntime\\Server\\ImsSvc";
const wchar_t classKey[] = L"SOFTWARE\\Microsoft\\WindowsRuntime\\ActivatableClassId\\";
const wchar_t firewallKey[] =
    L"SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\RestrictedServices\\Static\\System";
const wchar_t vendorClass[] = L"Windows.Phone.Restricted.Cellular.Rcs.Vendor.VendorRcsFactory";
const wchar_t *const serverClasses[] = {
    L"Windows.Phone.Restricted.Cellular.Rcs.ImsClientWatcher",
    L"Windows.Internal.Entitlement.ImsEntitlement",
    L"Windows.Phone.Restricted.Cellular.Rcs.RcsGeolocInfo",
    L"Windows.Phone.Restricted.Cellular.Rcs.MtsiMediaElement",
    L"Windows.Phone.Restricted.Cellular.Rcs.StRcs.StRcsWinRTFactory",
};
const wchar_t permissions[] =
    L"010014804801000054010000140000003000000002001c000100000011001400040000000101000000000010001000000200180108000000000014000b0000000101000000"
    L"00000512000000000014000b000000010100000000000513000000000014000b000000010100000000000504000000000018000b000000010200000000000f020000000100"
    L"0000000024000b000000010500000000000515000000d1a71aa1539e652f4b7f771add0a0000000038000b000000010a00000000000f0300000000040000502eb30038039d"
    L"7d04d93acd696f76f6dc95e8e446fa83df6f5b17e5ad34fe27000038000b000000010a00000000000f0300000000040000b0770ad29de60f68036b552f52ef4928b4ba566f"
    L"c7e5577490ab44428e32587a000028000b0000000106000000000005500000006e82279d5567f17ba55bdb3bcbdb036c65042dfa01010000000000050a0000000102000000"
    L"0000052000000021020000";

//
// Which provider answers for a part of the device management tree. The first one is what Windows
// has for the parts around these. A part comes after the one that contains it.
//
const wchar_t providerKey[] = L"SOFTWARE\\Microsoft\\Provisioning\\CSPs\\.\\ManagedObjects\\";
const wchar_t treeProvider[] = L"{D5173188-1EDC-4ae4-831E-A7F252C6F03A}";
const wchar_t imsProvider[] = L"{99E3B9D4-2A13-4ABB-A2E5-2442DAFF7EF2}";

const struct
{
    const wchar_t *Path;
    const wchar_t *Provider;
} providers[] = {
    {L"ConnMO\\IMS", imsProvider},
    {L"DCMO", treeProvider},
    {L"DCMO\\VOLTE", imsProvider},
    {L"DiagMon", imsProvider},
};

//
// The alerts of the SMS service are notifications of this app.
//
const wchar_t alertKey[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\PushNotifications\\Applications\\Windows.SystemToast.Messaging.SystemAlertNotification";
//
// MMS settings that an operator sends, by the number of their OMA document
//
const wchar_t documentKey[] = L"SOFTWARE\\Classes\\APPLICATION";
const wchar_t documentName[] = L"w4",
              documentProvider[] = L"{DD90B004-D1C6-4232-AA27-9288FC651E45}";

//
// The same as for the other events of the phone, which are next to it
//
const wchar_t voicemailEventKey[] =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\BackgroundModel\\EventSettings\\145";

const struct
{
    const wchar_t *Name;
    const wchar_t *Rule;
} firewallRules[] = {

#define RULE(filter, name)                                                                         \
    L"V2.0|" filter L"App=%SystemRoot%\\System32\\svchost.exe|Svc=imssvc|Name=" name L"|"
    {L"imssvc-1", RULE(L"Action=Allow|Dir=Out|Protocol=6|", L"Allow TCP traffic from imssvc")},
    {L"imssvc-2", RULE(L"Action=Allow|Dir=In|Protocol=6|", L"Allow TCP traffic to imssvc")},
    {L"imssvc-3", RULE(L"Action=Allow|Dir=Out|Protocol=17|", L"Allow UDP traffic from imssvc")},
    {L"imssvc-4", RULE(L"Action=Allow|Dir=In|Protocol=17|", L"Allow UDP traffic to imssvc")},
    {L"imssvc-5", RULE(L"Action=Block|Dir=Out|", L"Block other traffic from imssvc")},
};

void
WriteProvisioning()
{
    for (const auto &provider : providers)
    {
        Key key(std::wstring(providerKey) + provider.Path);
        key.Set(L"", provider.Provider);
    }
}

void
WriteMessaging()
{
    {
        Key alert(alertKey);
        alert.Set(L"Capabilities", 0x24FF);
        alert.Set(L"ApplicationType", 0x40000000);
        alert.Set(L"PackageMoniker", L"System");
    }
    Key document(documentKey);
    document.Set(documentName, documentProvider);
}

void
WriteVoicemail()
{
    Key event(voicemailEventKey);
    event.Set(L"ResourceSetType", L"CallingEvent");
    event.Set(L"BatterySaverOverride", 1);
    event.Set(L"TimeCritical", 1);
    event.Set(L"ExecutionDisabledOverride", 1);
    event.Set(L"RescheduleOnCancel", 0ul);
    event.Set(L"RescheduleOnAbort", 0ul);
}

//
// The class with which a caller ID app answers. Windows up to 22621 has one that works.
//
const struct
{
    const wchar_t *Classes, *File, *Original;
} callerIdClasses[] = {
    {classKey, L"CallerIdManager.dll", L"\\System32\\PhoneOm.dll"},
    {L"SOFTWARE\\WOW6432Node\\Microsoft\\WindowsRuntime\\ActivatableClassId\\",
     L"CallerIdManager32.dll", L"\\SysWOW64\\PhoneOm.dll"},
};
const wchar_t callerIdClass[] =
    L"Windows.ApplicationModel.Calls.Provider.PhoneCallOriginManager";

void
SetCallerIdManager(bool own)
{
    const HMODULE inbox = LoadLibraryExW(L"PhoneOm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (own && inbox && GetProcAddress(inbox, "PhoneIsVvmSetupComplete"))
    {
        return;
    }
    WCHAR windows[MAX_PATH] = {};
    GetSystemWindowsDirectoryW(windows, ARRAYSIZE(windows));
    for (const auto &entry : callerIdClasses)
    {
        Key key(std::wstring(entry.Classes) + callerIdClass);
        key.Set(L"DllPath", own ? g_folder + entry.File : windows + std::wstring(entry.Original));
        key.Set(L"ActivationType", 0ul);
        key.Set(L"Threading", 0ul);
        key.Set(L"TrustLevel", 0ul);
    }
}

void
WriteRcs()
{
    std::vector<BYTE> bytes;
    for (const wchar_t *p = permissions; *p; p += 2)
    {
        unsigned value;
        swscanf_s(p, L"%2x", &value);
        bytes.push_back(static_cast<BYTE>(value));
    }
    {
        Key server(serverKey);
        server.Set(L"ServerType", 2);
        server.Set(L"Permissions", REG_BINARY, bytes.data(), bytes.size());
        server.Set(L"ServiceName", L"ImsSvc");
        server.Set(L"IdentityType", 1);
        server.Set(L"Identity", L"nt authority\\localservice");
    }
    for (const wchar_t *name : serverClasses)
    {
        Key key(std::wstring(classKey) + name);
        key.Set(L"TrustLevel", 0ul);
        key.Set(L"ActivationType", 1);
        key.Set(L"Server", L"ImsSvc");
    }
    {
        Key key(std::wstring(classKey) + vendorClass);
        key.Set(L"TrustLevel", 2);
        key.Set(L"ActivationType", 0ul);
        key.Set(L"DllPath", g_folder + L"strcsfactory.dll");
        key.Set(L"Threading", 0ul);
    }
    Key firewall(firewallKey);
    for (const auto &rule : firewallRules)
    {
        firewall.Set(rule.Name, rule.Rule);
    }
}

void
DeleteKey(const std::wstring &path)
{
    const std::wstring full = g_prefix + path;
    HKEY key;
    //
    // The restore privilege lets this change the permissions, but not delete.
    //
    DWORD error = RegCreateKeyExW(g_root, full.c_str(), 0, nullptr,
                                  g_prefix.empty() ? REG_OPTION_BACKUP_RESTORE : 0,
                                  KEY_WRITE | WRITE_DAC, nullptr, &key, nullptr);
    if (!error)
    {
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (g_prefix.empty() &&
            ConvertStringSecurityDescriptorToSecurityDescriptorW(
                L"D:(A;;KA;;;SY)(A;;KA;;;BA)", SDDL_REVISION_1, &descriptor, nullptr))
        {
            error = RegSetKeySecurity(key, DACL_SECURITY_INFORMATION, descriptor);
            LocalFree(descriptor);
        }
        RegCloseKey(key);
    }
    if (!error)
    {
        error = RegDeleteKeyW(g_root, full.c_str()); // nothing is left below any of the keys
    }
    Check(error, path);
}

void
DeleteValue(const wchar_t *path,
            const wchar_t *name)
{
    HKEY key;
    if (!Check(RegCreateKeyExW(g_root, (g_prefix + path).c_str(), 0, nullptr,
                               g_prefix.empty() ? REG_OPTION_BACKUP_RESTORE : 0, KEY_WRITE, nullptr,
                               &key, nullptr),
               path))
    {
        return;
    }
    RegDeleteValueW(key, name);
    RegCloseKey(key);
}

void
RemoveProvisioning()
{
    for (size_t i = ARRAYSIZE(providers); i--;)
    {
        DeleteKey(std::wstring(providerKey) + providers[i].Path);
    }
}

void
RemoveMessaging()
{
    DeleteKey(alertKey);
    DeleteValue(documentKey, documentName);
}

void
RemoveVoicemail()
{
    DeleteKey(voicemailEventKey);
}

void
RemoveRcs()
{
    for (const wchar_t *name : serverClasses)
    {
        DeleteKey(std::wstring(classKey) + name);
    }
    DeleteKey(std::wstring(classKey) + vendorClass);
    DeleteKey(serverKey);
    for (const auto &rule : firewallRules)
    {
        DeleteValue(firewallKey, rule.Name);
    }
}

//
// Folders and permissions
//

#define SERVICE_SID L"S-1-5-80-512643105-2644060240-3946469211-1024615288-2648212978"

/*++

Routine Description:

    OW: the test does not run as SYSTEM and has to clean up.

--*/

PSECURITY_DESCRIPTOR
ServiceDescriptor()
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            (std::wstring(
                 L"D:(A;CIOI;GAKACCCR;;;" SERVICE_SID L")(A;CIOI;GAKACCCR;;;BA)(A;CIOI;GAKACCCR;;;SY)") +
             (g_prefix.empty() ? L"" : L"(A;CIOI;GA;;;OW)"))
                .c_str(),
            SDDL_REVISION_1, &descriptor, nullptr))
    {
        Check(GetLastError(), L"descriptor");
    }
    return descriptor;
}

/*++

Routine Description:

    The values in these keys come from the INF. The service writes there.

--*/

void
OpenServiceKeys()
{
    PSECURITY_DESCRIPTOR descriptor = ServiceDescriptor();
    PACL list = nullptr;
    BOOL present = FALSE, defaulted;
    if (!descriptor || !GetSecurityDescriptorDacl(descriptor, &present, &list, &defaulted))
    {
        return;
    }
    for (const wchar_t *name : {L"State", L"Parameters\\Entitlement", L"Parameters\\RCS"})
    {
        const std::wstring path =
            std::wstring(L"SYSTEM\\CurrentControlSet\\Services\\ImsSvc\\") + name;
        {
            Key key(path);
        }
        std::wstring object =
            (g_prefix.empty() ? L"MACHINE\\" : L"CURRENT_USER\\") + g_prefix + path;
        Check(SetNamedSecurityInfoW(&object[0], SE_REGISTRY_KEY,
                                    DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                    nullptr, nullptr, list, nullptr),
              path);
    }
    LocalFree(descriptor);
}

void
CreateFolders(const std::wstring &base)
{
    PSECURITY_DESCRIPTOR descriptor = ServiceDescriptor();
    if (!descriptor)
    {
        return;
    }
    SECURITY_ATTRIBUTES attributes = {sizeof(attributes), descriptor, FALSE};
    for (const std::wstring &folder :
         {base + L"\\Microsoft\\Windows\\ImsSvc", base + L"\\Microsoft\\Windows\\ImsSvc\\Config"})
    {
        //
        // Not trusted if it is there already and somebody else made it: then it gets the
        // permissions too.
        //
        if (!CreateDirectoryW(folder.c_str(), &attributes))
        {
            const DWORD error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS)
            {
                Check(error, folder);
                continue;
            }
            if (!SetFileSecurityW(folder.c_str(), DACL_SECURITY_INFORMATION, descriptor))
            {
                Check(GetLastError(), folder);
            }
        }
        if (!SetFileAttributesW(folder.c_str(), FILE_ATTRIBUTE_HIDDEN))
        {
            Check(GetLastError(), folder);
        }
    }
    LocalFree(descriptor);
}

//
// Task
//

const wchar_t taskFolder[] = L"\\Microsoft\\Windows\\Cellular",
              taskName[] = L"ImsSvc_TokenRenewalTask";

std::wstring
TaskXml()
{
    const std::wstring text = L"$(@" + g_folder + L"rcsservice.dll,-100";
    return L"<Task xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\" version=\"1.6\"><RegistrationInfo>"
           L"<URI>\\Microsoft\\Windows\\Cellular\\ImsSvc_TokenRenewalTask</URI>"
           L"<SecurityDescriptor>D:(A;;FA;;;BA)(A;;FA;;;SY)(A;;FA;;;" SERVICE_SID L")</SecurityDescriptor>"
           L"<Source>" +
           text + L"2)</Source><Author>" + text + L"3)</Author><Description>" + text +
           L"4)</Description></RegistrationInfo><Triggers/>"
           L"<Principals><Principal id=\"LocalService\"><UserId>S-1-5-19</UserId></Principal></Principals>"
           L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>true</DisallowStartIfOnBatteries>"
           L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><AllowHardTerminate>true</AllowHardTerminate><StartWhenAvailable>true</StartWhenAvailable>"
           L"<RunOnlyIfNetworkAvailable>true</RunOnlyIfNetworkAvailable><IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>"
           L"<MaintenanceSettings><Period>P1D</Period><Deadline>P2D</Deadline><Exclusive>false</Exclusive></MaintenanceSettings>"
           L"<AllowStartOnDemand>true</AllowStartOnDemand><Enabled>false</Enabled><Hidden>true</Hidden><RunOnlyIfIdle>true</RunOnlyIfIdle>"
           L"<DisallowStartOnRemoteAppSession>false</DisallowStartOnRemoteAppSession><UseUnifiedSchedulingEngine>true</UseUnifiedSchedulingEngine>"
           L"<WakeToRun>false</WakeToRun><ExecutionTimeLimit>PT5M</ExecutionTimeLimit><Priority>7</Priority>"
           L"<RestartOnFailure><Interval>PT5M</Interval><Count>3</Count></RestartOnFailure></Settings>"
           L"<Actions Context=\"LocalService\"><Exec><Command>%SystemRoot%\\System32\\sc.exe</Command><Arguments>start imssvc</Arguments></Exec>"
           L"<Exec><Command>%SystemRoot%\\System32\\sc.exe</Command><Arguments>control imssvc 129</Arguments></Exec></Actions></Task>";
}

HRESULT
Task(bool remove)
{
    ITaskServicePtr service;
    HRESULT hr = service.CreateInstance(__uuidof(TaskScheduler), nullptr, CLSCTX_INPROC_SERVER);
    if (SUCCEEDED(hr))
    {
        hr = service->Connect(_variant_t(), _variant_t(), _variant_t(), _variant_t());
    }
    if (FAILED(hr))
    {
        return hr;
    }
    ITaskFolderPtr root, folder;
    hr = service->GetFolder(_bstr_t(L"\\"), &root);
    if (FAILED(hr))
    {
        return hr;
    }
    if (remove)
    {
        hr = service->GetFolder(_bstr_t(taskFolder), &folder);
        if (SUCCEEDED(hr))
        {
            hr = folder->DeleteTask(_bstr_t(taskName), 0);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ||
                       hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)
                   ? S_OK
                   : hr;
    }
    IRegisteredTaskPtr task;
    const bool test = !g_prefix.empty();
    if (test)
    {
        return root->RegisterTask(_bstr_t(L"PhoneSetupTest"), _bstr_t(TaskXml().c_str()),
                                  TASK_VALIDATE_ONLY, _variant_t(), _variant_t(),
                                  TASK_LOGON_SERVICE_ACCOUNT, _variant_t(), &task);
    }
    hr = service->GetFolder(_bstr_t(taskFolder), &folder);
    if (FAILED(hr))
    {
        hr = root->CreateFolder(_bstr_t(taskFolder), _variant_t(), &folder);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    //
    // An update keeps the task as it is: the service turns it on and changes its times.
    //
    if (SUCCEEDED(folder->GetTask(_bstr_t(taskName), &task)))
    {
        return S_OK;
    }
    return folder->RegisterTask(_bstr_t(taskName), _bstr_t(TaskXml().c_str()), TASK_CREATE,
                                _variant_t(L"S-1-5-19"), _variant_t(), TASK_LOGON_SERVICE_ACCOUNT,
                                _variant_t(L"D:(A;;FA;;;BA)(A;;FA;;;SY)(A;;FA;;;" SERVICE_SID L")"),
                                &task);
}
} // namespace

namespace
{

/*++

Routine Description:

    The work itself. base: the folder of ProgramData

--*/

DWORD
Run(const std::wstring &base,
    bool undo)
{
    if (g_part == PartProvisioning)
    {
        undo ? RemoveProvisioning() : WriteProvisioning();
        return g_failed;
    }
    if (g_part == PartMessaging)
    {
        undo ? RemoveMessaging() : WriteMessaging();
        return g_failed;
    }
    if (g_part == PartVoicemail)
    {
        undo ? RemoveVoicemail() : WriteVoicemail();
        return g_failed;
    }
    if (g_part == PartCallerId)
    {
        SetCallerIdManager(!undo);
        return g_failed;
    }
    if (undo)
    {
        RemoveRcs();
    }
    else
    {
        WriteRcs();
        OpenServiceKeys();
        CreateFolders(base);
    }
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr))
    {
        hr = undo && !g_prefix.empty() ? S_OK : Task(undo);
        CoUninitialize();
    }
    if (FAILED(hr))
    {
        Check(static_cast<DWORD>(hr), L"task");
    }
    return g_failed;
}

//
// As a service of its own
//

wchar_t g_service[64]; // one for each part, because PnP can run them at the same time
std::wstring g_data;
bool g_undo;

void WINAPI
ServiceMain(DWORD,
            LPWSTR *)
{
    const SERVICE_STATUS_HANDLE handle = RegisterServiceCtrlHandlerExW(
        g_service, [](DWORD control, DWORD, void *, void *) -> DWORD
        { return control == SERVICE_CONTROL_INTERROGATE ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED; },
        nullptr);
    if (!handle)
    {
        return;
    }
    SERVICE_STATUS status = {SERVICE_WIN32_OWN_PROCESS, SERVICE_RUNNING};
    SetServiceStatus(handle, &status);
    status.dwWin32ExitCode =
        Check(EnablePrivileges(), L"privileges of the service") ? Run(g_data, g_undo) : g_failed;
    status.dwCurrentState = SERVICE_STOPPED;
    SetServiceStatus(handle, &status);
}

DWORD
RunAsService(const wchar_t *path,
             bool undo)
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!manager)
    {
        Check(GetLastError(), L"service manager");
        return g_failed;
    }
    const std::wstring command = L"\"" + std::wstring(path) + L"\" " + partNames[g_part] +
                                 L" /service" + (undo ? L" /remove" : L"");
    const DWORD access = SERVICE_START | SERVICE_QUERY_STATUS | SERVICE_CHANGE_CONFIG | DELETE;
    //
    // Without a list of privileges it gets all those of LocalSystem.
    //
    SC_HANDLE service = CreateServiceW(
        manager, g_service, g_service, access, SERVICE_WIN32_OWN_PROCESS, SERVICE_DEMAND_START,
        SERVICE_ERROR_NORMAL, command.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    DWORD error = service ? 0 : GetLastError();
    if (error ==
        ERROR_SERVICE_EXISTS) // left behind by a run that was cut off, maybe of an older package
    {
        service = OpenServiceW(manager, g_service, access);
        error = service && ChangeServiceConfigW(service, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE,
                                                SERVICE_NO_CHANGE, command.c_str(), nullptr,
                                                nullptr, nullptr, nullptr, nullptr, nullptr)
                    ? 0
                    : GetLastError();
    }
    if (!error && !StartServiceW(service, 0, nullptr))
    {
        error = GetLastError();
    }
    if (!error)
    {
        SERVICE_STATUS status = {};
        error = ERROR_TIMEOUT;
        for (int i = 0; i < 600; i++, Sleep(100))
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
    if (service)
    {
        DeleteService(service);
        CloseServiceHandle(service);
    }
    CloseServiceHandle(manager);
    Check(error, L"as a service");
    return error;
}
} // namespace

int
wmain(int count,
      wchar_t **arguments)
{
    int part = 0;
    while (part < PartNone && (count < 2 || _wcsicmp(arguments[1], partNames[part])))
    {
        part++;
    }
    const bool service = count >= 3 && !_wcsicmp(arguments[2], L"/service"),
               test = count >= 5 && !_wcsicmp(arguments[2], L"/test");
    const int plain = service ? 3 : test ? 5 : 2;
    const bool undo = count == plain + 1 && !_wcsicmp(arguments[count - 1], L"/remove");
    if (part == PartNone || (count != plain && !undo))
    {
        printf("PhoneSetup rcs|provisioning|messaging [/remove | /test <path below HKCU> <folder> "
               "[/remove]]\n");
        return ERROR_BAD_ARGUMENTS;
    }
    g_part = static_cast<Part>(part);
    swprintf_s(g_service, L"PhoneSetup-%ls", partNames[part]);
    WCHAR path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length == ARRAYSIZE(path))
    {
        return ERROR_FILENAME_EXCED_RANGE;
    }
    g_folder.assign(path, wcsrchr(path, L'\\') + 1);
    if (test)
    {
        g_root = HKEY_CURRENT_USER;
        g_prefix = std::wstring(arguments[3]) + L"\\";
        return static_cast<int>(Run(arguments[4], undo));
    }
    PWSTR known = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &known)))
    {
        return ERROR_PATH_NOT_FOUND;
    }
    g_data = known;
    CoTaskMemFree(known);
    if (service)
    {
        g_undo = undo;
        const SERVICE_TABLE_ENTRYW table[] = {{g_service, ServiceMain}, {}};
        return StartServiceCtrlDispatcherW(table) ? static_cast<int>(g_failed)
                                                  : static_cast<int>(GetLastError());
    }
    const DWORD error = EnablePrivileges();
    if (error == ERROR_NOT_ALL_ASSIGNED)
    {
        return static_cast<int>(RunAsService(path, undo));
    }
    return Check(error, L"privileges") ? static_cast<int>(Run(g_data, undo))
                                       : static_cast<int>(g_failed);
}
