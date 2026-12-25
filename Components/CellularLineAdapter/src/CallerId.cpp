/*++

Module Name:

    CallerId.cpp

Abstract:

    The app that the user chose to look up callers. The service of 19564 sent it an event for every
    call, took its answer and told it about calls that were dismissed. Later services still keep
    the choice, but send neither event, and their PhoneOm.dll drops the answer.

    The answer comes from CallerIdManager.dll, through the channel.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "ChannelInternal.h"
#include <appmodel.h>
#include <roapi.h>
#include <sddl.h>
#include <winstring.h>
#include <memory>

namespace
{
enum CallerIdEvent
{
    EventCallerIdWanted = 62,
    EventCallDismissed = 71
};

struct CallerIdWanted
{
    GUID Details; // the class that a background task gets
    GUID Request;
    WCHAR Number[64];
};

struct CallDismissed
{
    GUID Details;
    GUID Line;
    WCHAR Number[64];
    WCHAR Name[80];
    FILETIME Time;
    WCHAR Text[160]; // the old service left it empty
    DWORD Reason;
};

static_assert(sizeof(CallerIdWanted) == 160 && sizeof(CallDismissed) == 652,
              "of the background tasks");

//
// What the app was asked, until the call ends
//
struct Request
{
    GUID Id;
    DWORD Call;
    std::wstring Family;
};

const size_t mostRequests = 16;

SRWLOCK g_requestLock = SRWLOCK_INIT;
std::vector<Request> g_requests;

//
// For the reply by text, which can come after the end
//
struct
{
    GUID Line;
    CallRecord Call;
    ULONGLONG Time;
} g_lastDismissed;

const ULONGLONG replyTime = 60000;

//
// An app that wants to be the one that is asked
//
struct Candidate
{
    std::wstring Dialog, UserModelId;
    GUID Id;
};

SRWLOCK g_candidateLock = SRWLOCK_INIT;
Candidate g_candidate;

const WCHAR choiceKey[] = L"Software\\Microsoft\\CallAndMessagingEnhancement\\CallOriginApp";

template <typename Function>
Function
SystemFunction(LPCWSTR module,
               LPCSTR name)
{
    const HMODULE loaded = LoadLibraryExW(module, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return loaded ? reinterpret_cast<Function>(GetProcAddress(loaded, name)) : nullptr;
}

/*++

Routine Description:

    The functions of PhoneOm.dll need a connection to the phone service, which is this process. It
    is only made once an app wants to know about calls, and stays.

--*/

bool
ConnectToService()
{
    static const bool connected = []
    {
        const auto initialize =
            SystemFunction<HRESULT(STDAPICALLTYPE *)()>(L"PhoneOm.dll", "PhoneAPIInitialize");
        const HRESULT hr = initialize ? initialize() : HRESULT_FROM_WIN32(GetLastError());
        if (FAILED(hr))
        {
            Log("caller ID, connection: %08lx", hr);
        }
        return SUCCEEDED(hr);
    }();
    return connected;
}

/*++

Routine Description:

    Whether the phone service still sends the events. Then this leaves them to it.

--*/

bool
ServiceSendsEvents()
{
    static const bool sends = []
    {
        const BYTE *image = reinterpret_cast<const BYTE *>(GetModuleHandleW(L"PhoneService.dll"));
        if (!image)
        {
            return true; // not the real service
        }
        static const char text[] = "CallOriginDataRequestTrigger fired";
        const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(image);
        const auto *headers = reinterpret_cast<const IMAGE_NT_HEADERS *>(image + dos->e_lfanew);
        const IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(headers);
        for (WORD i = 0; i < headers->FileHeader.NumberOfSections; i++, section++)
        {
            if (memcmp(section->Name, ".rdata", 7) || section->Misc.VirtualSize < sizeof(text))
            {
                continue;
            }
            const BYTE *data = image + section->VirtualAddress;
            for (DWORD k = 0; k <= section->Misc.VirtualSize - sizeof(text); k++)
            {
                if (data[k] == 'C' && !memcmp(data + k, text, sizeof(text) - 1))
                {
                    return true;
                }
            }
        }
        return false;
    }();
    return sends;
}

bool
RunsInService()
{
    DWORD session;
    return ProcessIdToSessionId(GetCurrentProcessId(), &session) && !session;
}

/*++

Routine Description:

    The package family of the app that the user chose, or nothing.

--*/

std::wstring
ChosenFamily()
{
    WCHAR id[APPLICATION_USER_MODEL_ID_MAX_LENGTH] = {};
    DWORD size = sizeof(id);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, choiceKey, L"ActiveCallOriginAppUserModelId",
                     RRF_RT_REG_SZ, nullptr, id, &size))
    {
        return std::wstring();
    }
    const WCHAR *end = wcschr(id, L'!');
    return end ? std::wstring(id, end - id) : std::wstring();
}

/*++

Routine Description:

    The user who registered an event.

--*/

std::wstring
UserOfEvent(const GUID &event)
{
    //
    // The offset of the user id is all that the phone service reads from it too.
    //
    static const auto query = SystemFunction<HRESULT(NTAPI *)(const GUID *, void *, BYTE **)>(
        L"api-ms-win-core-bicltapi-l1-1-6.dll", "BiQueryBrokeredEvent");
    static const auto release = SystemFunction<void(NTAPI *)(void *)>(
        L"api-ms-win-core-bicltapi-l1-1-6.dll", "BiFreeMemory");
    const size_t userOffset = 40;
    UINT64 reserved = 0;
    BYTE *info = nullptr;
    std::wstring user;
    if (!query || !release || FAILED(query(&event, &reserved, &info)) || !info)
    {
        return user;
    }
    if (const DWORD offset = *reinterpret_cast<const DWORD *>(info + userOffset))
    {
        LPWSTR text = nullptr;
        if (IsValidSid(info + offset) && ConvertSidToStringSidW(info + offset, &text))
        {
            user = text;
            LocalFree(text);
        }
    }
    release(info);
    return user;
}

/*++

Routine Description:

    Whether the user lets the app see phone calls, under "Phone calls" in the privacy settings. The
    service asks the same.

--*/

bool
UserAllows(const std::wstring &user,
           const std::wstring &family)
{
    //
    // Windows.Internal.CapabilityAccess.CapabilityAccess. The object got more methods over time, so
    // its interface is checked as well; this one is that of 26100 to 29712.
    //
    const IID factoryId = {
        0x518f3880, 0x4e5c, 0x4524, {0xab, 0x03, 0xcd, 0x01, 0x33, 0x6b, 0x21, 0x78}};
    const IID accessId = {
        0x0f8e44dd, 0xee48, 0x4b95, {0xa5, 0x24, 0xf4, 0xce, 0xb2, 0x14, 0xab, 0x7e}};
    const size_t createSlot = 6, optionsSlot = 11, statusSlot = 19;
    const int allowed = 3;
    typedef HRESULT(STDMETHODCALLTYPE * Create)(IUnknown *, HSTRING, HSTRING, HSTRING, IUnknown **);
    typedef HRESULT(STDMETHODCALLTYPE * SetOptions)(IUnknown *, int);
    typedef HRESULT(STDMETHODCALLTYPE * GetStatus)(IUnknown *, int *);
    auto method = [](IUnknown *object, size_t slot)
    { return (*reinterpret_cast<void ***>(object))[slot]; };

    const WCHAR className[] = L"Windows.Internal.CapabilityAccess.CapabilityAccess";
    const WCHAR capability[] = L"phoneCall";
    HSTRING_HEADER headers[4];
    HSTRING texts[4] = {};
    IUnknown *factory = nullptr, *object = nullptr, *access = nullptr;
    int status = 0;
    HRESULT hr = user.empty() ? E_INVALIDARG
                              : WindowsCreateStringReference(className, ARRAYSIZE(className) - 1,
                                                             &headers[0], &texts[0]);
    if (SUCCEEDED(hr))
    {
        hr = WindowsCreateStringReference(user.c_str(), static_cast<UINT32>(user.size()),
                                          &headers[1], &texts[1]);
    }
    if (SUCCEEDED(hr))
    {
        hr = WindowsCreateStringReference(capability, ARRAYSIZE(capability) - 1, &headers[2],
                                          &texts[2]);
    }
    if (SUCCEEDED(hr))
    {
        hr = WindowsCreateStringReference(family.c_str(), static_cast<UINT32>(family.size()),
                                          &headers[3], &texts[3]);
    }
    if (SUCCEEDED(hr))
    {
        hr = RoGetActivationFactory(texts[0], factoryId, reinterpret_cast<void **>(&factory));
    }
    if (SUCCEEDED(hr))
    {
        hr = reinterpret_cast<Create>(method(factory, createSlot))(factory, texts[1], texts[2],
                                                                   texts[3], &object);
    }
    if (SUCCEEDED(hr))
    {
        hr = object->QueryInterface(accessId, reinterpret_cast<void **>(&access));
    }
    if (SUCCEEDED(hr))
    {
        hr = reinterpret_cast<SetOptions>(method(access, optionsSlot))(access, 1);
    }
    if (SUCCEEDED(hr))
    {
        hr = reinterpret_cast<GetStatus>(method(access, statusSlot))(access, &status);
    }
    for (IUnknown *used : {access, object, factory})
    {
        if (used)
        {
            used->Release();
        }
    }
    return SUCCEEDED(hr) && status == allowed;
}

/*++

Routine Description:

    The events that an app registered for one of the triggers, of all users who allow it.

--*/

std::vector<GUID>
EventsOf(const std::wstring &family,
         CallerIdEvent type)
{
    static const auto enumerate =
        SystemFunction<HRESULT(STDAPICALLTYPE *)(UINT *, GUID **, LPCWSTR, int)>(
            L"SystemEventsBrokerClient.dll", "SebEnumerateEventsByType");
    std::vector<GUID> events;
    GUID *found = nullptr;
    UINT count = 0;
    if (family.empty() || !enumerate || FAILED(enumerate(&count, &found, family.c_str(), type)))
    {
        return events;
    }
    for (UINT i = 0; found && i < count; i++)
    {
        if (UserAllows(UserOfEvent(found[i]), family))
        {
            events.push_back(found[i]);
        }
    }
    LocalFree(found);
    return events;
}

void
Signal(const std::vector<GUID> &events,
       const std::wstring &family,
       const void *data,
       UINT size)
{
    static const auto signal =
        SystemFunction<HRESULT(STDAPICALLTYPE *)(GUID, const void *, UINT, LPCWSTR)>(
            L"SystemEventsBrokerClient.dll", "SebSignalEvent");
    for (const GUID &event : events)
    {
        const HRESULT hr = signal ? signal(event, data, size, family.c_str()) : E_NOTIMPL;
        if (FAILED(hr))
        {
            Log("caller ID event: %08lx", hr);
        }
    }
}

/*++

Routine Description:

    What the phone service found out about a caller. It looks through the contacts on its own time.
    Returns false if it does not know the call.

--*/

bool
FindContact(DWORD call,
            std::wstring &name,
            bool &picture)
{
    //
    // PH_CALL_INFO of the reduced service, and of all others
    //
    const size_t reducedSize = 6124, reducedId = 2916, reducedPicture = 1264, id = 3044,
                 pictureOffset = 1392, nameLength = 80;
    static const auto getState = SystemFunction<HRESULT(STDAPICALLTYPE *)(BYTE **, UINT *, void *)>(
        L"PhoneOm.dll", "PhoneGetState");
    BYTE counts[256];
    BYTE *calls = nullptr;
    UINT count = 0;
    bool found = false;
    if (!ConnectToService() || !getState || FAILED(getState(&calls, &count, counts)) || !calls)
    {
        return false;
    }
    const size_t size = count ? LocalSize(calls) / count : 0;
    const bool reduced = size == reducedSize;
    for (UINT i = 0; size >= reducedSize && i < count; i++)
    {
        const BYTE *info = calls + i * size;
        if (*reinterpret_cast<const DWORD *>(info + (reduced ? reducedId : id)) != call)
        {
            continue;
        }
        const WCHAR *text = reinterpret_cast<const WCHAR *>(info);
        name.assign(text, wcsnlen(text, nameLength));
        picture = *reinterpret_cast<const WCHAR *>(info + (reduced ? reducedPicture : pictureOffset));
        found = true;
    }
    LocalFree(calls);
    return found;
}

struct Lookup
{
    DWORD Call;
    std::wstring Number;
};

/*++

Routine Description:

    Asks the app about a caller, unless the contacts already have the name and the picture.

--*/

void CALLBACK
AskApp(PTP_CALLBACK_INSTANCE instance,
       void *parameter)
{
    const std::unique_ptr<Lookup> lookup(static_cast<Lookup *>(parameter));
    const std::wstring family = ChosenFamily();
    CallbackMayRunLong(instance);
    const HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    const std::vector<GUID> events = EventsOf(family, EventCallerIdWanted);
    if (!events.empty() || !EventsOf(family, EventCallDismissed).empty())
    {
        std::wstring name;
        bool picture = false;
        for (int i = 0; i < 5 && name.empty(); i++)
        {
            Sleep(100);
            FindContact(lookup->Call, name, picture);
        }
        KeepContactName(lookup->Call, name);
        Request request = {{}, lookup->Call, family};
        if (!events.empty() && (name.empty() || !picture) &&
            SUCCEEDED(CoCreateGuid(&request.Id)))
        {
            CallerIdWanted wanted = {};
            wanted.Details = {
                0x88c0dc64, 0xe224, 0x46e1, {0x80, 0xa9, 0xa5, 0x58, 0x2a, 0x01, 0xbd, 0x70}};
            wanted.Request = request.Id;
            wcsncpy_s(wanted.Number, lookup->Number.c_str(), _TRUNCATE);
            AcquireSRWLockExclusive(&g_requestLock);
            if (g_requests.size() >= mostRequests)
            {
                g_requests.erase(g_requests.begin());
            }
            g_requests.push_back(request);
            ReleaseSRWLockExclusive(&g_requestLock);
            Signal(events, family, &wanted, sizeof(wanted));
        }
    }
    if (SUCCEEDED(apartment))
    {
        RoUninitialize();
    }
}

void CALLBACK
TellDismissed(PTP_CALLBACK_INSTANCE,
              void *parameter)
{
    const std::unique_ptr<CallDismissed> dismissed(static_cast<CallDismissed *>(parameter));
    const std::wstring family = ChosenFamily();
    const HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    Signal(EventsOf(family, EventCallDismissed), family, dismissed.get(), sizeof(*dismissed));
    if (SUCCEEDED(apartment))
    {
        RoUninitialize();
    }
}

/*++

Routine Description:

    The package family and the user model id of the client, from its token.

--*/

HRESULT
IdentifyClient(HANDLE pipe,
               std::wstring &family,
               std::wstring &userModelId)
{
    typedef LONG(WINAPI * ReadToken)(HANDLE, UINT32 *, PWSTR);
    static const auto readFamily =
        SystemFunction<ReadToken>(L"kernelbase.dll", "GetPackageFamilyNameFromToken");
    static const auto readModel =
        SystemFunction<ReadToken>(L"kernelbase.dll", "GetApplicationUserModelIdFromToken");
    HANDLE token = nullptr;
    if (!readFamily || !readModel)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    if (!ImpersonateNamedPipeClient(pipe))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    DWORD error = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &token) ? 0
                                                                                : GetLastError();
    if (!RevertToSelf())
    {
        TerminateProcess(GetCurrentProcess(),
                         ERROR_CANNOT_IMPERSONATE); // never go on as somebody else
    }
    WCHAR text[APPLICATION_USER_MODEL_ID_MAX_LENGTH] = {};
    UINT32 size = ARRAYSIZE(text);
    if (!error)
    {
        error = readFamily(token, &size, text);
    }
    if (!error)
    {
        family = text;
        size = ARRAYSIZE(text);
        error = readModel(token, &size, text);
    }
    if (!error)
    {
        userModelId = text;
    }
    if (token)
    {
        CloseHandle(token);
    }
    return HRESULT_FROM_WIN32(error);
}

void
MakeCandidateTheChoice(const GUID &id)
{
    std::wstring userModelId;
    AcquireSRWLockShared(&g_candidateLock);
    if (g_candidate.Id == id)
    {
        userModelId = g_candidate.UserModelId;
    }
    ReleaseSRWLockShared(&g_candidateLock);
    if (userModelId.empty())
    {
        return;
    }
    //
    // Through the service, which keeps a copy of the value.
    //
    const int callerId = 2;
    const auto set = SystemFunction<HRESULT(STDAPICALLTYPE *)(int, LPCWSTR)>(
        L"PhoneOm.dll", "PhoneSetActiveAppByType");
    const HRESULT hr = ConnectToService() && set ? set(callerId, userModelId.c_str()) : E_FAIL;
    if (FAILED(hr))
    {
        Log("caller ID app: %08lx", hr);
    }
}
} // namespace

/*++

Routine Description:

    Whether the state of a call is one that the app is asked about.

--*/

bool
WantsCallerId(const CallRecord &call)
{
    return !call.Number.empty() &&
           (call.State == CallIncoming || call.State == CallDialing || call.State == CallActive ||
            call.State == CallHeld);
}

/*++

Routine Description:

    PhoneIncomingCallDismissedReason for a reason of the end of the call.

--*/

DWORD
DismissReason(DWORD endReason)
{
    switch (endReason)
    {
    case 2:
    case 4:
    case 17:
        return DismissedRejected;
    case 6:
    case 8:
    case 9:
    case 29:
        return DismissedConnectionLost;
    }
    return DismissedUnknown;
}

void
AskCallerIdApp(const CallRecord &call)
{
    if (!RunsInService() || ServiceSendsEvents() || ChosenFamily().empty())
    {
        return;
    }
    Lookup *lookup = new Lookup{call.Id, call.Number};
    if (!TrySubmitThreadpoolCallback(AskApp, lookup, nullptr))
    {
        delete lookup;
    }
}

void
ReportDismissed(const GUID &line,
                const CallRecord &call,
                DWORD reason)
{
    AcquireSRWLockExclusive(&g_requestLock);
    for (size_t i = g_requests.size(); i--;)
    {
        if (g_requests[i].Call == call.Id)
        {
            g_requests.erase(g_requests.begin() + i);
        }
    }
    g_lastDismissed = {line, call, GetTickCount64()};
    ReleaseSRWLockExclusive(&g_requestLock);
    if (!RunsInService() || ServiceSendsEvents() || ChosenFamily().empty())
    {
        return;
    }
    CallDismissed *dismissed = new CallDismissed();
    dismissed->Details = {
        0x7478f1a6, 0xc1bb, 0x4a4c, {0xb7, 0xd2, 0x6d, 0x4c, 0xc3, 0x4d, 0xff, 0xfd}};
    dismissed->Line = line;
    wcsncpy_s(dismissed->Number, call.Number.c_str(), _TRUNCATE);
    wcsncpy_s(dismissed->Name, (call.Contact.empty() ? call.Name : call.Contact).c_str(),
              _TRUNCATE);
    GetSystemTimeAsFileTime(&dismissed->Time);
    dismissed->Reason = reason;
    if (!TrySubmitThreadpoolCallback(TellDismissed, dismissed, nullptr))
    {
        delete dismissed;
    }
}

/*++

Routine Description:

    Takes the parts of an answer from the text of the command: category, its description, location,
    name and picture. What the app did not set stays as it was.

--*/

bool
ReadCallOrigin(LPCWSTR text,
               DWORD parts,
               CallOrigin &origin)
{
    struct
    {
        DWORD Part;
        std::wstring *Text;
        size_t Size;
    } const fields[] = {{OriginCategory, &origin.Category, 80},
                        {OriginDescription, &origin.Description, 128},
                        {OriginLocation, &origin.Location, 100},
                        {OriginName, &origin.Name, 80},
                        {OriginPicture, &origin.Picture, 260}};
    for (const auto &field : fields)
    {
        const WCHAR *end = wcschr(text, channelSeparator);
        const std::wstring value = end ? std::wstring(text, end) : std::wstring(text);
        if (value.size() >= field.Size || (!end && &field != &fields[ARRAYSIZE(fields) - 1]))
        {
            return false;
        }
        if (parts & field.Part)
        {
            *field.Text = value;
        }
        text = end ? end + 1 : text + value.size();
    }
    return !*text;
}

std::wstring
WriteCallOrigin(const CallOrigin &origin)
{
    return origin.Category + channelSeparator + origin.Description + channelSeparator +
           origin.Location + channelSeparator + origin.Name + channelSeparator + origin.Picture;
}

/*++

Routine Description:

    The user sends a text instead of taking the call. The old service told the app so in addition
    to the end of the call.

--*/

HRESULT
TextReplied(LPCWSTR number)
{
    CallRecord call = {};
    GUID line = {};
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (!e.Line)
            {
                continue;
            }
            Lock lock(e.State->Section);
            for (const CallRecord &c : e.State->Calls)
            {
                if (c.State == CallIncoming && c.Number == number)
                {
                    call = c;
                    line = e.Id;
                }
            }
        }
    }
    AcquireSRWLockShared(&g_requestLock);
    if (!call.Id && g_lastDismissed.Call.Number == number &&
        GetTickCount64() - g_lastDismissed.Time < replyTime)
    {
        call = g_lastDismissed.Call;
        line = g_lastDismissed.Line;
    }
    ReleaseSRWLockShared(&g_requestLock);
    if (!call.Id)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    ReportDismissed(line, call, DismissedTextReply);
    return S_OK;
}

/*++

Routine Description:

    The answer of the app. The name also goes to the phone service, in place of one from the
    network, so that it is shown everywhere and gets into the call history.

--*/

HRESULT
SetCallOrigin(HANDLE pipe,
              const ChannelRequest &request)
{
    std::wstring family, userModelId;
    HRESULT hr = IdentifyClient(pipe, family, userModelId);
    if (FAILED(hr))
    {
        return hr;
    }
    if (_wcsicmp(family.c_str(), ChosenFamily().c_str()))
    {
        return E_ACCESSDENIED;
    }
    DWORD call = 0;
    AcquireSRWLockShared(&g_requestLock);
    for (const Request &asked : g_requests)
    {
        if (asked.Id == request.Line && asked.Family == family)
        {
            call = asked.Call;
        }
    }
    ReleaseSRWLockShared(&g_requestLock);
    if (!call)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    IUnknown *line;
    LineState *state;
    CallRecord record;
    hr = FindCall(call, &line, &state, record);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = state->SetOrigin(call, request.Text, request.A);
    line->Release();
    state->Release();
    return hr;
}

/*++

Routine Description:

    Whether the client is the caller ID app (returned in A), or the question to the user whether it
    may be. The question returns the id of its dialog.

--*/

HRESULT
CallerIdApp(HANDLE pipe,
            const ChannelRequest &request,
            ChannelReply &reply)
{
    std::wstring family, userModelId;
    HRESULT hr = IdentifyClient(pipe, family, userModelId);
    if (FAILED(hr))
    {
        return hr;
    }
    const bool chosen = !_wcsicmp(family.c_str(), ChosenFamily().c_str());
    switch (request.A)
    {
    case ChannelCallerIdIsChosen:
        reply.A = chosen;
        return S_OK;
    case ChannelCallerIdDialogState:
        reply.A = chosen;
        return DialogState(request.Text);
    case ChannelCallerIdAsk:
        break;
    default:
        return E_INVALIDARG;
    }
    if (chosen)
    {
        reply.A = TRUE;
        return S_FALSE; // nothing to ask
    }
    //
    // An app that does not wait for the event would only be in the way.
    //
    if (EventsOf(family, EventCallerIdWanted).empty() || !*request.Text)
    {
        return E_ACCESSDENIED;
    }
    Candidate candidate = {L"", userModelId, {}};
    hr = CoCreateGuid(&candidate.Id);
    if (FAILED(hr))
    {
        return hr;
    }
    AcquireSRWLockExclusive(&g_candidateLock);
    const std::wstring last = g_candidate.Dialog;
    if (!last.empty() && DialogState(last.c_str()) == S_OK)
    {
        ReleaseSRWLockExclusive(&g_candidateLock);
        return HRESULT_FROM_WIN32(ERROR_BUSY); // one question at a time
    }
    g_candidate = candidate;
    ReleaseSRWLockExclusive(&g_candidateLock);

    PhoneDialog dialog;
    dialog.Title = PhoneText(TextCallerIdTitle);
    dialog.Text = PhoneText(TextCallerIdQuestion, {request.Text});
    dialog.Buttons = {PhoneText(TextCallerIdSet), PhoneText(TextCallerIdCancel)};
    dialog.Chosen = MakeCandidateTheChoice;
    dialog.Line = candidate.Id;
    const std::wstring id = ShowPhoneDialog(dialog);
    AcquireSRWLockExclusive(&g_candidateLock);
    if (g_candidate.Id == candidate.Id)
    {
        g_candidate.Dialog = id;
    }
    ReleaseSRWLockExclusive(&g_candidateLock);
    wcsncpy_s(reply.Text, id.c_str(), _TRUNCATE);
    return id.empty() ? E_FAIL : S_OK;
}
