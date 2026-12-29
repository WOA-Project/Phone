/*++

Module Name:

    PhoneFront.cpp

Abstract:

    See PhoneFront.h. PhoneFrontServer.cpp has the functions of the interface.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneFront.h"
#include "RcsPresence.h"
#include <aclapi.h>
#include <rpcdcep.h>
#include <sddl.h>
#include <wrl/wrappers/corewrappers.h>
#include <algorithm>

namespace
{
const HRESULT NotFound = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
const size_t MaximumNotices = 256;

//
// Type of a line that belongs to a SIM
//
const GUID CellularLineType = {0x961f4efe, 0x05dc, 0x4269, {0x9f, 0xab, 0x1d, 0x98, 0xd3, 0x23, 0x9a, 0xe6}};

//
// PH_ERROR for each verb of a call, and for the settings of a line
//
const BYTE ErrorOfVerb[] = {13, 4,  25, 8,  10, 9,  5,  3,  7,  4,  6,  24, 24, 24, 4,
                            31, 32, 33, 34, 35, 36, 37, 39, 40, 41, 42, 45, 46, 47, 48};
const DWORD ErrorNoService = 18;
const DWORD ErrorSetting = 19;
const DWORD ErrorVideoCallingSetting = 50;
const DWORD ErrorVoicemailSetting = 11;

//
// PH_CALLSTATEREASON of a line that cannot call, and what the user is told
//
enum BlockedReason : DWORD
{
    BlockedNot = 0,
    BlockedByPin = 5,
    BlockedByPuk = 21,
    BlockedByRoaming = 24
};
const DWORD ErrorPinNeeded = 27;
const DWORD ErrorRoaming = 30;

//
// Access rules of Windows by name. The phone service still uses the same names.
//
const ULONG RpcEndpointObject = 8;
const ULONG RpcInterfaceObject = 9;
const WCHAR EndpointAccess[] = L"DefaultRpcAccess";
const WCHAR EndpointFallback[] = L"D:(A;;GR;;;IU)(A;;GR;;;AC)(A;;GR;;;AU)";
const WCHAR InternalAccess[] = L"PhoneRpc\\InternalInterface";
const WCHAR PublicAccess[] = L"PhoneRpc\\PublicInterface";
const WCHAR DriverHosts[] = L"D:(A;;0x1f0000;;;S-1-5-84-0-0-0-0-0)";
const ULONG MaximumCalls = 1234;
const NTSTATUS NameNotFound = static_cast<NTSTATUS>(0xC0000034);

using QueryAccess = NTSTATUS(NTAPI *)(ULONG type, PCWSTR name, PSECURITY_DESCRIPTOR *access);
using FreeAccess = void(NTAPI *)(PSECURITY_DESCRIPTOR access);

struct AccessRules
{
    PSECURITY_DESCRIPTOR Rules = nullptr;
    FreeAccess Free = nullptr; // null: LocalFree

    AccessRules() = default;
    AccessRules(const AccessRules&) = delete;
    AccessRules& operator=(const AccessRules&) = delete;

    ~AccessRules()
    {
        if (Rules != nullptr)
        {
            (Free != nullptr) ? Free(Rules) : static_cast<void>(LocalFree(Rules));
        }
    }
};

HRESULT ReadAccess(ULONG type, PCWSTR name, AccessRules& rules)
{
    static const HMODULE module = LoadLibraryExW(L"api-ms-win-security-accesshlpr-l1-1-0.dll", nullptr,
                                                 LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto query = (module == nullptr) ? nullptr
                                           : reinterpret_cast<QueryAccess>(reinterpret_cast<void *>(
                                                 GetProcAddress(module, "QueryTransientObjectSecurityDescriptor")));
    if (query == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    const NTSTATUS status = query(type, name, &rules.Rules);
    if (status < 0)
    {
        rules.Rules = nullptr;
        return (status == NameNotFound) ? HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) : HRESULT_FROM_NT(status);
    }
    rules.Free = reinterpret_cast<FreeAccess>(
        reinterpret_cast<void *>(GetProcAddress(module, "FreeTransientObjectSecurityDescriptor")));
    return S_OK;
}

HRESULT TextToAccess(PCWSTR text, AccessRules& rules)
{
    return ConvertStringSecurityDescriptorToSecurityDescriptorW(text, SDDL_REVISION_1, &rules.Rules, nullptr)
               ? S_OK
               : HRESULT_FROM_WIN32(GetLastError());
}

//
// _GetUpdatedSecurityDescriptor: the first rules together with those of the second ones
//
HRESULT MergeAccess(const AccessRules& first, const AccessRules& second, AccessRules& merged)
{
    PACL list = nullptr;
    PACL more = nullptr;
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    if (!GetSecurityDescriptorDacl(first.Rules, &present, &list, &defaulted) ||
        !GetSecurityDescriptorDacl(second.Rules, &present, &more, &defaulted))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    ULONG count = 0;
    PEXPLICIT_ACCESSW entries = nullptr;
    DWORD error = GetExplicitEntriesFromAclW(more, &count, &entries);
    PACL all = nullptr;
    if (error == ERROR_SUCCESS)
    {
        error = SetEntriesInAclW(count, entries, list, &all);
        LocalFree(entries);
    }
    if (error == ERROR_SUCCESS)
    {
        //
        // Of its own, with a copy of the list
        //
        SECURITY_DESCRIPTOR rules;
        DWORD size = 0;
        InitializeSecurityDescriptor(&rules, SECURITY_DESCRIPTOR_REVISION);
        SetSecurityDescriptorDacl(&rules, TRUE, all, FALSE);
        MakeSelfRelativeSD(&rules, nullptr, &size);
        merged.Rules = LocalAlloc(LMEM_FIXED, size);
        if ((merged.Rules == nullptr) || !MakeSelfRelativeSD(&rules, merged.Rules, &size))
        {
            error = (merged.Rules == nullptr) ? ERROR_OUTOFMEMORY : GetLastError();
        }
        LocalFree(all);
    }
    return HRESULT_FROM_WIN32(error);
}

class Guard
{
    SRWLOCK& m_lock;

public:
    explicit Guard(SRWLOCK& lock) : m_lock(lock)
    {
        AcquireSRWLockExclusive(&m_lock);
    }

    ~Guard()
    {
        ReleaseSRWLockExclusive(&m_lock);
    }

    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
};
}

FrontListener::~FrontListener()
{
    if (m_available != nullptr)
    {
        CloseHandle(m_available);
    }
}

HRESULT FrontListener::Initialize(const int *events, UINT count)
{
    if (events != nullptr)
    {
        m_events.assign(events, events + count);
    }
    HRESULT hr = CoCreateGuid(&m_name);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // The clients wait for it, and nobody else than the service sets it.
    //
    AccessRules rules;
    hr = TextToAccess(L"D:(A;;GA;;;SY)(A;;GA;;;OW)(A;;0x00100000;;;IU)(A;;0x00100000;;;AC)", rules);
    if (FAILED(hr))
    {
        return hr;
    }
    WCHAR guid[40];
    StringFromGUID2(m_name, guid, ARRAYSIZE(guid));
    SECURITY_ATTRIBUTES security = {sizeof(security), rules.Rules, FALSE};
    m_available = CreateEventW(&security, FALSE, FALSE, (std::wstring(L"Global\\PhoneFront_") + guid).c_str());
    return (m_available != nullptr) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

void FrontListener::Notify(const FRONT_NOTICE& notice)
{
    const Guard guard(m_lock);
    if (std::none_of(m_events.begin(), m_events.end(),
                     [&](int wanted) { return (wanted == 0) || (wanted == notice.Event); }))
    {
        return;
    }
    try
    {
        if (m_notices.size() >= MaximumNotices)
        {
            m_lost = true;
        }
        else if (!m_lost)
        {
            m_notices.push_back(notice);
        }
    }
    catch (const std::exception&)
    {
        m_lost = true;
    }
    if (m_lost)
    {
        m_notices.clear();
    }
    SetEvent(m_available);
}

HRESULT FrontListener::GetNotice(FRONT_NOTICE *notice, int *lost)
{
    const Guard guard(m_lock);
    *notice = {};
    *lost = m_lost;
    if (m_lost)
    {
        m_lost = false;
        return S_OK;
    }
    if (m_notices.empty())
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    *notice = m_notices.front();
    m_notices.pop_front();
    if (!m_notices.empty())
    {
        SetEvent(m_available);
    }
    return S_OK;
}

PhoneFront::PhoneFront(PhoneCommands *commands, RecordingControl *recording, LineFacts *facts,
                       EmergencyMode *emergency, CallProgress *progress, SpecialNumberList *numbers,
                       CallHistory *history)
    : m_commands(commands), m_recording(recording), m_facts(facts), m_history(history), m_emergency(emergency), m_progress(progress),
      m_numbers(numbers)
{
    m_progress->AddRef();
    m_numbers->AddRef();
}

PhoneFront::~PhoneFront()
{
    m_numbers->Release();
    m_progress->Release();
}

HRESULT PhoneFront::StartServer(const GUID& factory)
{
    AccessRules endpoint;
    HRESULT hr = ReadAccess(RpcEndpointObject, EndpointAccess, endpoint);
    if (FAILED(hr))
    {
        hr = TextToAccess(EndpointFallback, endpoint);
    }
    AccessRules internalRules;
    AccessRules publicRules;
    AccessRules drivers;
    AccessRules internalMerged;
    AccessRules publicMerged;
    if (SUCCEEDED(hr))
    {
        hr = ReadAccess(RpcInterfaceObject, InternalAccess, internalRules);
    }
    if (SUCCEEDED(hr))
    {
        hr = ReadAccess(RpcInterfaceObject, PublicAccess, publicRules);
    }
    if (SUCCEEDED(hr))
    {
        hr = TextToAccess(DriverHosts, drivers);
    }
    if (SUCCEEDED(hr))
    {
        hr = MergeAccess(internalRules, drivers, internalMerged);
    }
    if (SUCCEEDED(hr))
    {
        hr = MergeAccess(publicRules, internalRules, publicMerged);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // The packages for SIM and IMS lines can both be in this process, with a copy of this module
    // each. RPC then has one interface with two managers, and the object id says which one is meant.
    // It keeps using what the first module has registered, so none of them may be unloaded. The
    // original had an interface group, but that can have an interface only once.
    //
    HMODULE module;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<PCWSTR>(&InternalAccess), &module))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    WCHAR protocol[] = L"ncalrpc";
    WCHAR name[60];
    wcscpy_s(name, FrontEndpoint);
    const size_t length = wcslen(name);
    StringFromGUID2(factory, name + length, static_cast<int>(ARRAYSIZE(name) - length));
    RPC_STATUS status = RpcServerUseProtseqEpW(reinterpret_cast<RPC_WSTR>(protocol), RPC_C_PROTSEQ_MAX_REQS_DEFAULT,
                                               reinterpret_cast<RPC_WSTR>(name), endpoint.Rules);
    if ((status != RPC_S_OK) && (status != RPC_S_DUPLICATE_ENDPOINT)) // it stays until the process ends
    {
        return HRESULT_FROM_WIN32(status);
    }

    m_id = factory;
    status = RpcObjectSetType(&m_id, &m_id);
    if ((status != RPC_S_OK) && (status != RPC_S_ALREADY_REGISTERED))
    {
        return HRESULT_FROM_WIN32(status);
    }

    const struct
    {
        RPC_IF_HANDLE Interface;
        PSECURITY_DESCRIPTOR Access;
    } interfaces[] = {{ServePhoneFrontInternal_v1_0_s_ifspec, internalMerged.Rules},
                      {ServePhoneFrontPublic_v1_0_s_ifspec, publicMerged.Rules}};
    for (const auto& entry : interfaces)
    {
        status = RpcServerRegisterIf3(entry.Interface, &m_id,
                                      static_cast<const RPC_SERVER_INTERFACE *>(entry.Interface)->DefaultManagerEpv,
                                      RPC_IF_AUTOLISTEN | RPC_IF_ALLOW_SECURE_ONLY | RPC_IF_ALLOW_LOCAL_ONLY,
                                      MaximumCalls, static_cast<unsigned int>(-1), nullptr, entry.Access);
        if (status != RPC_S_OK)
        {
            return HRESULT_FROM_WIN32(status);
        }
        m_interfaces.push_back(entry.Interface);
    }
    return S_OK;
}

HRESULT PhoneFront::Start(const GUID& factory)
try
{
    //
    // The events keep this until Shutdown takes them away.
    //
    const ComPtr<PhoneFront> self(this);
    PhoneCommands::Events commands;
    commands.Failed = [self](const GUID& line, DWORD verb, int setting, HRESULT) {
        self->OnFailed(line, verb, setting);
    };
    commands.SettingModified = [self](const GUID& line, int setting, HRESULT result) {
        const int event = (setting == SettingVoicemailAddress) ? FrontEventVoicemailNumberSet
                          : (setting == SettingCallForwarding) ? FrontEventForwardingSet
                                                               : FrontEventVideoCallingSet;
        self->Notify(event, line, FAILED(result) ? ErrorSetting : 0);
    };
    commands.AskVideoCharges = [self](DWORD callId) {
        self->m_progress->AskVideoCharges([commands = self->m_commands, callId](bool dontAskAgain) {
            commands->ChargesConfirmedForAddVideo(callId, dontAskAgain);
        });
    };
    m_commands->SetEvents(commands);
    if (m_recording != nullptr)
    {
        RecordingControl::Events recording;
        recording.StateChanged = [self] { self->Notify(FrontEventCalls, GUID_NULL, 0); };
        recording.Failed = [self](const GUID& line, DWORD request, HRESULT) { self->OnFailed(line, request, 0); };
        m_recording->SetEvents(recording);
    }
    m_facts->SetChanged([self](const GUID& line, int event) { self->Notify(event, line, 0); });
    m_emergency->SetWantsToCall([self](const GUID& line) { self->Notify(FrontEventEmergencyCall, line, 0); });

    SetPhoneFront(this);
    const HRESULT hr = StartServer(factory);
    if (FAILED(hr))
    {
        SetPhoneFront(nullptr);
    }
    return hr;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

void PhoneFront::Shutdown()
{
    m_commands->SetEvents({});
    if (m_recording != nullptr)
    {
        m_recording->SetEvents({});
    }
    m_facts->SetChanged({});
    m_emergency->SetWantsToCall({});

    SetPhoneFront(nullptr);
    for (RPC_IF_HANDLE entry : m_interfaces)
    {
        RpcServerUnregisterIfEx(entry, &m_id, TRUE); // waits for the calls. A listener stays until its client is gone
    }
    m_interfaces.clear();
    std::vector<ComPtr<FrontListener>> listeners;
    const Guard guard(m_lock);
    listeners.swap(m_listeners);
}

void PhoneFront::Notify(int event, const GUID& line, DWORD value)
{
    const FRONT_NOTICE notice = {event, line, value};
    const Guard guard(m_lock);
    for (const ComPtr<FrontListener>& listener : m_listeners)
    {
        listener->Notify(notice);
    }
}

HRESULT PhoneFront::AddListener(const int *events, UINT count, FrontListener **listener)
{
    ComPtr<FrontListener> added;
    added.Attach(new FrontListener);
    const HRESULT hr = added->Initialize(events, count);
    if (SUCCEEDED(hr))
    {
        const Guard guard(m_lock);
        m_listeners.push_back(added);
        *listener = added.Detach();
    }
    return hr;
}

void PhoneFront::RemoveListener(FrontListener *listener)
{
    const Guard guard(m_lock);
    m_listeners.erase(std::remove_if(m_listeners.begin(), m_listeners.end(),
                                     [&](const ComPtr<FrontListener>& known) { return known.Get() == listener; }),
                      m_listeners.end());
}

//
// _HandleRequestFailure
//
void PhoneFront::OnFailed(const GUID& line, DWORD verb, int setting)
{
    if ((verb == 0) && (setting == 0))
    {
        return; // the end of the emergency callback mode, nobody is told
    }
    DWORD error = ErrorSetting;
    DWORD bit = 0;
    if (_BitScanForward(&bit, verb) && (bit < ARRAYSIZE(ErrorOfVerb)))
    {
        error = ErrorOfVerb[bit];
    }
    else if (setting == SettingVoicemailAddress)
    {
        error = ErrorVoicemailSetting;
    }
    else if (setting == SettingVideoCalling)
    {
        error = ErrorVideoCallingSetting;
    }

    LineServiceInfo service;
    if (SUCCEEDED(m_facts->GetServiceInfo(line, &service)) && (service.ServiceOn == 0))
    {
        error = ErrorNoService;
    }
    Notify(FrontEventError, line, error);
    m_progress->OnRequestFailed(line, error);
}

HRESULT PhoneFront::CallCommand(DWORD verb, DWORD callId, DWORD other)
{
    switch (verb)
    {
    case VerbConference:
        return m_commands->Conference(callId, other);
    case VerbPrivate:
        return m_commands->Private(callId);
    case VerbEnableLocalVideo:
        return m_commands->SetLocalVideo(callId, true);
    case VerbDisableLocalVideo:
        return m_commands->SetLocalVideo(callId, false);
    case VerbAddVideo:
        return m_commands->AddVideo(callId);
    case VerbDropVideo:
        return m_commands->DropVideo(callId);
    case VerbAcceptVideo:
        return m_commands->AcceptVideo(callId);
    case VerbRejectVideo:
        return m_commands->RejectVideo(callId);
    case VerbSetVideoPaused:
        return m_commands->SetVideoPaused(callId, static_cast<int>(other));
    case VerbAcceptTextCall:
        return m_commands->AcceptUpgradingRealTimeTextCall(callId);
    case VerbUpgradeToTextCall:
        return m_commands->UpgradeToRealTimeTextCall(callId);
    case VerbDowngradeFromTextCall:
        return m_commands->DowngradeFromRealTimeTextCall(callId);
    }
    if (verb == LookupRequestRepeat)
    {
        if (!m_commands->HasCall(callId))
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        m_history->RepeatLookup(callId);
        return S_OK;
    }
    if (m_recording == nullptr)
    {
        return E_NOINTERFACE;
    }
    switch (verb)
    {
    case RecordingRequestStart:
        return m_recording->StartRecording(callId);
    case RecordingRequestPause:
        return m_recording->PauseRecording(callId);
    case RecordingRequestFinish:
        return m_recording->FinishRecording(callId);
    default:
        return E_INVALIDARG;
    }
}

HRESULT PhoneFront::SendText(DWORD callId, PCWSTR text)
{
    return m_commands->SendRealTimeTextData(callId, text);
}

HRESULT PhoneFront::LineCommand(DWORD command, const GUID& line, DWORD value)
{
    switch (command)
    {
    case LineTransfer:
        return m_commands->ExplicitCallTransfer(line);
    case LineRefreshCallForwarding:
        return m_commands->RefreshCallForwardingState(line);
    case LineAskCallerIdSupport:
        return m_commands->InitiateRetrievalOfCIDRestrictionSupport(line);
    case LineExitEmergencyMode:
    {
        //
        // The original client never said which line. Its service then found none.
        //
        GUID found = line;
        return ((line != GUID_NULL) || m_facts->FindEmergencyLine(&found))
                   ? m_commands->ExitEmergencyCallbackMode(found)
                   : NotFound;
    }
    case LineRefreshEmergencyMode:
        m_emergency->Refresh(line);
        return S_OK;
    case LineRefreshVideoCalling:
        return m_commands->RefreshVideoCallingSetting(line);
    case LineSetVideoSharing:
        return m_commands->SetVideoCapabilitySharingSettings(line, value);
    case LineActivateVoicemail:
        return m_commands->ActivateVisualVoicemail(line);
    case LineDeactivateVoicemail:
        return m_commands->DeactivateVisualVoicemail(line);
    case LineSyncVoicemail:
        return m_commands->StartVoicemailSync(line, value);
    case LineMarkVoicemailSetUp:
        return m_commands->MarkVvmSetupComplete(line, static_cast<int>(value));
    case LineMarkDataNoticeSeen:
        return m_commands->MarkDataAffinityNotificationSeen(line);
    case LineForeground:
    {
        const Guard guard(m_lock);
        m_foreground = line;
        return S_OK;
    }
    default:
        return E_INVALIDARG;
    }
}

HRESULT PhoneFront::AskLine(DWORD question, const GUID& line, int *first, DWORD *second)
{
    switch (question)
    {
    case LineIsVoicemailSetUp:
        return m_commands->IsVvmSetupComplete(line, first);
    case LineSupportsVoicemailSettings:
        return m_commands->GetSupportsLocalVvmConfig(line, first);
    case LineRoamingRestriction:
        return m_commands->IsVoiceRoamingRestrictionActive(line, first);
    case LineVideoSwitchUsable:
        return IsVideoSwitchUsable(line, first);
    case LineVideoSharing:
    {
        UINT value = 0;
        const HRESULT hr = m_commands->GetVideoCapabilitySharingSettings(line, first, &value);
        *second = value;
        return hr;
    }
    default:
        return E_INVALIDARG;
    }
}

//
// The end of PhoneLinePublicInfo of 23595. Windows has shortened the structure since. For the lines of a SIM only,
// as PhoneLine.CellularDetails.
//
HRESULT PhoneFront::GetSimDetails(const GUID& line, FRONT_SIM_DETAILS *details)
{
    LineInfo info = {};
    LineServiceInfo service = {};
    HRESULT hr = m_facts->GetInfo(line, &info);
    if (SUCCEEDED(hr))
    {
        hr = (info.Type == CellularLineType) ? m_facts->GetServiceInfo(line, &service) : E_NOTIMPL;
    }
    if (SUCCEEDED(hr))
    {
        details->SimState = service.Value16;
        details->SimSlot = info.Value37;
        details->ModemOn = service.ServiceOn;
        details->RejectCode = service.Value15;
    }
    return hr;
}

HRESULT PhoneFront::GetPlaceText(DWORD which, const GUID& line, PWSTR text, UINT size)
{
    return ((which & (LinePlaceText | LinePlaceLogo)) != 0) ? GetBrandingText(which, line, text, size) : E_INVALIDARG;
}

HRESULT PhoneFront::GetLineText(DWORD which, const GUID& line, PWSTR text, UINT size)
{
    switch (which)
    {
    case LineVoicemailBranding:
        return m_commands->GetVisualVoicemailBranding(line, text, size);
    case LineBranding:
        return GetBrandingText(which, line, text, size);
    case LineNetworkAlert:
        return m_commands->GetNetworkAlertText(text, size);
    default:
        return E_INVALIDARG;
    }
}

HRESULT PhoneFront::GetBrandingText(DWORD which, const GUID& line, PWSTR text, UINT size)
{
    //
    // Both stay empty for a line that is not known, as in the original.
    //
    LineInfo info = {};
    LineServiceInfo service = {};
    m_facts->GetInfo(line, &info);
    m_facts->GetServiceInfo(line, &service);
    return (which == LineBranding) ? CreateBrandingText(info, service, text, size)
                                   : CreatePlaceText(which, info, service, text, size);
}

//
// Its text is always empty. A line without a colour gives -1; the original had the accent colour
// of the start screen of a phone then.
//
HRESULT PhoneFront::GetAggregateBranding(int *known, int *color)
{
    GUID line;
    {
        const Guard guard(m_lock);
        line = m_foreground;
    }
    *known = 0;
    *color = -1;
    if (line == GUID_NULL)
    {
        return S_OK;
    }
    LineInfo info;
    const HRESULT hr = m_facts->GetInfo(line, &info);
    if (SUCCEEDED(hr))
    {
        *known = 1;
        *color = info.Color;
    }
    return hr;
}

HRESULT PhoneFront::CallVoicemail(const GUID& line)
{
    std::wstring number;
    HRESULT hr = m_facts->GetVoicemailNumber(line, number);
    DWORD reason = BlockedNot;
    if (SUCCEEDED(hr))
    {
        hr = m_commands->IsServiceBlocked(line, &reason);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    if ((reason == BlockedByPin) || (reason == BlockedByPuk) || (reason == BlockedByRoaming))
    {
        m_progress->OnRequestFailed(line, (reason == BlockedByRoaming) ? ErrorRoaming : ErrorPinNeeded);
        return S_OK;
    }
    if (number.empty())
    {
        const ComPtr<PhoneCommands> commands(m_commands);
        m_progress->AskVoicemailNumber(
            [commands, line](PCWSTR typed) {
                VoicemailAddressSetting setting = {1, L""};
                wcsncpy_s(setting.Address, typed, _TRUNCATE);
                return commands->ModifyLineSetting(line, SettingVoicemailAddress, &setting, sizeof(setting));
            },
            [line](PCWSTR typed, PCWSTR name) { DialPhoneNumber(line, typed, name); });
        return S_OK;
    }
    return DialPhoneNumber(line, number.c_str(), nullptr);
}

HRESULT PhoneFront::IsVideoSwitchUsable(const GUID& line, int *usable)
{
    *usable = FALSE;
    if (ReadPhoneNumber(SettingsKey, L"EnableIR94Feature", 0) == 0)
    {
        return S_OK;
    }
    LineServiceInfo service;
    const HRESULT hr = m_facts->GetServiceInfo(line, &service);
    if (SUCCEEDED(hr))
    {
        *usable = ((service.Features & FeatureVideoSwitch) != 0) && !m_commands->HasActiveCall() && !IsTextPhoneOn();
    }
    return hr;
}

//
// Without the consent of the user to share them, the capabilities of others are not looked up.
//
HRESULT PhoneFront::GetVideoCapabilities(const GUID& defaultLine, PCWSTR number, int *capabilities)
{
    int sharing = 0;
    UINT second = 0;
    *capabilities = 0;
    HRESULT hr = m_commands->GetVideoCapabilitySharingSettings(defaultLine, &sharing, &second);
    if (FAILED(hr))
    {
        return hr;
    }
    if (sharing == 0)
    {
        *capabilities = VideoCapabilityCall;
        return S_OK;
    }

    LineServiceInfo service;
    WCHAR uri[64] = L"";
    hr = m_facts->GetServiceInfo(defaultLine, &service);
    if (SUCCEEDED(hr))
    {
        hr = GetTelUri(number, service.Country, uri, ARRAYSIZE(uri));
    }
    ComPtr<IRcsPresenceManager> manager;
    if (SUCCEEDED(hr))
    {
        hr = CreateRcsPresenceManager(true, &manager);
    }
    return SUCCEEDED(hr)
               ? manager->RequestCapabilities(
                     Microsoft::WRL::Wrappers::HStringReference(uri, static_cast<UINT>(wcslen(uri))).Get(),
                     capabilities)
               : hr;
}
