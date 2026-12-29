/*++

Module Name:

    CodeDialer.cpp

Abstract:

    Dialling for lines with a SIM: DialQueue, and the parts of PhoneController and CallProgress
    that go with it, of the 23595 phone service.

    Later services give a line everything that was dialled. For a code they have already made a
    call by then, which is reported as ended as soon as the code is on its way.

    What cannot be the same:

    - The service no longer says whether a code was typed on the dial pad. The original refused
      codes from elsewhere, for example from a link. Here they are taken, except those that change
      the PIN: too many wrong ones lock the SIM.
    - It cuts a number at the first p or w. A comma still arrives.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallHistory.h"
#include "CallProgress.h"
#include "SystemEventTriggers.h"

namespace
{
const HRESULT CannotDial = 0x801888E2;
const HRESULT NoSuchCommand = HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);

const DWORD PauseLength = 3000;
const long LastSimEntry = 1000;
const OPERATION FirstTonesOperation = 0x4000000000000000; // the service counts from 0
const WCHAR SessionEnded[] = L"SUPSVCMARKER_USSDSESSIONTERMINATED";
const WCHAR NoticeSound[] = L"ms-winsoundevent:NotificationToast";

const DWORD TechnologyCdma = 1;
const int RegistrationRoaming = 6;
const int RegistrationRoamingOther = 8;

const DWORD CallTalking = 3;
const DWORD CallIdle = 5;
const UINT64 CallHasState = 0x20;

enum TextId : UINT
{
    TextSimShortcutName = 10062, // shortcut, number, name
    TextSimShortcut = 10063,     // shortcut, number
    TextPhone = 10064,
    TextPhoneQuestion = 10065,
    TextCall = 10067,
    TextWaiting = 10071,
    TextOnlyFromDialPad = 10085,
    TextCancel = 10092,
    TextSend = 10115,
    TextClose = 10116,
    TextOk = 50007
};

enum InCallCommand
{
    ReleaseActive = 0,
    ReleaseActiveAcceptOther = 1,
    HoldActiveAcceptOther = 2,
    Conference = 3,
    ReleaseParty = 4,
    Command18 = 5,
    Command19 = 6,
    PrivateWithParty = 7,
    ReleaseHeld = 8
};

//
// As far as it is needed
//
struct CellularComponentInfo
{
    BYTE Reserved[108];
    WCHAR SimId[16];
    BYTE Rest[128];
};
static_assert(offsetof(CellularComponentInfo, SimId) == 108, "CellularComponentInfo");

DWORD& CallIdOf(OldCallUpdate& update)
{
    return *reinterpret_cast<DWORD *>(update.Data);
}

UINT64& CallFieldsOf(OldCallUpdate& update)
{
    return *reinterpret_cast<UINT64 *>(update.Data + 8);
}

DWORD& CallStateOf(OldCallUpdate& update)
{
    return *reinterpret_cast<DWORD *>(update.Data + 760);
}

struct Guard
{
    CRITICAL_SECTION& Section;

    explicit Guard(CRITICAL_SECTION& section) : Section(section)
    {
        EnterCriticalSection(&Section);
    }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
    ~Guard()
    {
        LeaveCriticalSection(&Section);
    }
};

std::wstring CloseText()
{
    return PhoneText((ReadPhoneNumber(SettingsKey, L"UseOKForUssdDialogs", FALSE) != FALSE) ? TextOk : TextClose);
}

}

// PhoneLine properties 35 and 36 arrive independently. The provider has already
// resolved the settings of this line and converted the list to a delimited string.
void CodeDialer::OnConfigurationChanged(const OldLineConfig& config)
{
    DWORD mask;
    CopyMemory(&mask, config.Data, sizeof(mask));
    Guard guard(m_lock);
    if (mask & 0x200)
    {
        DWORD ignore;
        CopyMemory(&ignore, config.Data + 1572, sizeof(ignore));
        m_ignoreUssdExclusions = ignore != 0;
    }
    if (mask & 0x400)
    {
        static_assert(sizeof(m_ussdExclusions) == 1024, "Old line configuration list");
        CopyMemory(m_ussdExclusions, config.Data + 1576, sizeof(m_ussdExclusions));
        if (wcsnlen(m_ussdExclusions, ARRAYSIZE(m_ussdExclusions)) == ARRAYSIZE(m_ussdExclusions))
        {
            m_ussdExclusions[0] = 0;
        }
    }
}

bool CodeDialer::IsUssdExclusion(PCWSTR number)
{
    WCHAR list[ARRAYSIZE(m_ussdExclusions)];
    {
        Guard guard(m_lock);
        if (m_ignoreUssdExclusions)
        {
            return false;
        }
        CopyMemory(list, m_ussdExclusions, sizeof(list));
    }
    PWSTR next = nullptr;
    for (PWSTR token = wcstok_s(list, L";", &next); token; token = wcstok_s(nullptr, L";", &next))
    {
        if (_wcsicmp(token, number) == 0)
        {
            return true;
        }
    }
    return false;
}

CodeDialer::CodeDialer(OldLine *line, OldCellularLine *cellular, const LineContext& context)
    : m_line(line), m_cellular(cellular), m_numbers(context.Numbers), m_progress(context.Progress),
      m_history(context.History), m_triggers(context.Triggers), m_lineId(context.LineId)
{
    InitializeCriticalSection(&m_lock);
    m_line->AddRef();
    m_cellular->AddRef();
    m_numbers->AddRef();
    if (m_progress != nullptr)
    {
        m_progress->AddRef();
    }
    if (m_history != nullptr)
    {
        m_history->AddRef();
    }
    if (m_triggers != nullptr)
    {
        m_triggers->AddRef();
    }
}

CodeDialer::~CodeDialer()
{
    SetHost(nullptr);
    if (m_triggers != nullptr)
    {
        m_triggers->Release();
    }
    if (m_history != nullptr)
    {
        m_history->Release();
    }
    if (m_progress != nullptr)
    {
        m_progress->Release();
    }
    m_numbers->Release();
    m_cellular->Release();
    m_line->Release();
    DeleteCriticalSection(&m_lock);
}

void CodeDialer::SetHost(OldLineHost *host)
{
    OldLineHost *old;
    {
        Guard guard(m_lock);
        old = m_host;
        m_host = host;
        if (host != nullptr)
        {
            host->AddRef();
        }
        else
        {
            m_calls.clear();
            m_ignoreUssdExclusions = true;
            m_ussdExclusions[0] = 0;
            m_tones.clear();
            Replace(m_result, nullptr);
            Replace(m_ussd, nullptr);
            Replace(m_question, nullptr);
        }
    }
    SafeRelease(old);
}

OldLineHost *CodeDialer::GetHost()
{
    Guard guard(m_lock);
    if (m_host != nullptr)
    {
        m_host->AddRef();
    }
    return m_host;
}

DWORD CodeDialer::GetCallState(DWORD callId)
{
    Guard guard(m_lock);
    for (const Call& call : m_calls)
    {
        if (call.Id == callId)
        {
            return call.State;
        }
    }
    return CallIdle;
}

bool CodeDialer::HasCall()
{
    Guard guard(m_lock);
    return !m_calls.empty();
}

DialContext CodeDialer::GetContext(PCWSTR number)
{
    DialContext context;
    if ((number[0] == L'#') && (number[1] == L'#')) // the only codes with a setting of the SIM
    {
        CellularComponentInfo info = {};
        if (SUCCEEDED(m_cellular->GetCellularApiComponentInfo(&info)))
        {
            context.SimId.assign(info.SimId, wcsnlen(info.SimId, ARRAYSIZE(info.SimId)));
        }
    }

    Guard guard(m_lock);
    context.Cdma = m_technology == TechnologyCdma;
    context.Roaming = (m_registration == RegistrationRoaming) || (m_registration == RegistrationRoamingOther);
    return context;
}

//
// The network, over the notices of codes
//
std::wstring CodeDialer::GetTitle()
{
    Guard guard(m_lock);
    return m_operator.empty() ? PhoneText(TextPhone) : m_operator;
}

//
// Tells the service that nothing became of the call it made.
//
void CodeDialer::EndCall(const Request& request)
{
    OldLineHost *host = GetHost();
    if (host == nullptr)
    {
        return;
    }
    const auto update = std::make_unique<OldCallUpdate>();
    CallIdOf(*update) = request.CallId;
    CallFieldsOf(*update) = CallHasState;
    CallStateOf(*update) = CallIdle;
    host->OperationComplete(S_OK, request.Operation);
    host->OnCallsChanged(update.get(), 1);
    host->Release();
}

HRESULT CodeDialer::EndCallLater(const Request& request)
{
    return RunLater([self = Reference<CodeDialer>(this), request] { self.Object->EndCall(request); });
}

//
// PhoneController::_CheckDialRequestType and _ExecuteVerb
//
HRESULT CodeDialer::DialNumber(const Request& request)
{
    if (m_history == nullptr)
    {
        return StartCall(request);
    }
    m_history->OnDial(m_lineId, request.CallId, request.Number.c_str());
    const HRESULT hr = StartCall(request);
    if (FAILED(hr))
    {
        m_history->OnDialFailed(request.CallId);
    }
    return hr;
}

HRESULT CodeDialer::StartCall(const Request& request)
{
    PCWSTR number = request.Number.c_str();
    if (m_numbers->IsEmergencyNumber(number))
    {
        {
            Guard guard(m_lock);
            m_emergencyCall = request.CallId;
        }
        const HRESULT hr =
            m_cellular->DialEmergencyCall(&request.CallId, number, request.CallerId, request.Operation);
        if (SUCCEEDED(hr) && (m_triggers != nullptr))
        {
            m_triggers->OnEmergencyCall();
        }
        return hr;
    }

    //
    // The service shows this line as usable, so until the modem has said which numbers are
    // emergency numbers, it is left to the modem to refuse.
    //
    if (m_numbers->HasNumbers())
    {
        {
            Guard guard(m_lock);
            if (!m_serviceOn)
            {
                return HRESULT_FROM_WIN32(ERROR_NO_NETWORK);
            }
        }
        DWORD reason = 0;
        if (SUCCEEDED(m_line->IsServiceBlocked(&reason)) && (reason != 0))
        {
            return E_ACCESSDENIED;
        }
    }
    return m_line->Dial(&request.CallId, request.Options, number, request.CallerId,
                        request.HasText ? request.Text.c_str() : nullptr, request.Operation);
}

//
// A number, perhaps with more behind a pause: each part of that is sent as tones.
//
HRESULT CodeDialer::DialString(Request& request, PCWSTR number, PCWSTR pauses)
{
    std::vector<std::wstring> tones;
    for (PCWSTR c = pauses; (c != nullptr) && (*c != 0) && (*c != L'w'); c++)
    {
        if ((*c == L',') || (*c == L'p'))
        {
            tones.emplace_back();
        }
        else if (!tones.empty())
        {
            tones.back() += *c;
        }
    }
    request.Number = number;
    {
        Guard guard(m_lock);
        if (!tones.empty() || (m_tonesCall == request.CallId))
        {
            m_tones = std::move(tones);
            m_tonesCall = request.CallId;
            m_tonesStarted = 0;
        }
    }
    return DialNumber(request);
}

HRESULT CodeDialer::ExecuteInCallCode(const DialAction& action)
{
    if (action.Count != 0)
    {
        return NoSuchCommand;
    }

    static const int commands[] = {ReleaseHeld, ReleaseActive, ReleaseActiveAcceptOther, HoldActiveAcceptOther,
                                   Conference};
    const DWORD code = action.Code & ~CodeInCall;
    if (code < ARRAYSIZE(commands))
    {
        return m_cellular->ExecuteInCallCommand(commands[code], 0);
    }
    if (code == 0x18)
    {
        return m_cellular->ExecuteInCallCommand(Command18, 0);
    }
    if (code == 0x19)
    {
        return m_cellular->ExecuteInCallCommand(Command19, 0);
    }
    return m_cellular->ExecuteInCallCommand((code < 0x20) ? ReleaseParty : PrivateWithParty, code & 0xF);
}

void CodeDialer::ExecuteServiceCode(const DialAction& action)
{
    //
    // The original showed the waiting notice afterwards. A line that answers at once would then
    // have its answer replaced.
    //
    const bool network = (action.Code & CodeNetworkText) != 0;
    if ((action.Code & CodeSilent) == 0)
    {
        if (network)
        {
            ShowUssd(true, false, {});
        }
        else
        {
            ShowResult(true, {});
        }
    }

    const HRESULT hr = m_cellular->ExecuteServiceCode(&action, 2);
    if (FAILED(hr))
    {
        if (network)
        {
            Guard guard(m_lock);
            Replace(m_ussd, nullptr);
            m_ussdWaiting = false;
        }
        ShowResult(false, ServiceCodeErrorText(hr));
    }
}

//
// N# dials entry N of the phone book on the SIM, after a question.
//
void CodeDialer::DialFromSim(const Request& request, PCWSTR place)
{
    const long entry = wcstol(place, nullptr, 10);
    WCHAR name[80] = L"";
    WCHAR number[64] = L"";

    HRESULT hr = ((entry >= 1) && (entry < LastSimEntry)) ? S_OK : E_INVALIDARG;
    if (SUCCEEDED(hr))
    {
        hr = m_cellular->ReadSimPhonebookEntry(entry - 1, name, ARRAYSIZE(name), number, ARRAYSIZE(number));
    }
    if (SUCCEEDED(hr))
    {
        hr = (number[0] != 0) ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    if (SUCCEEDED(hr))
    {
        Request call(request);
        call.Number = number;
        hr = AskToDial(call, place, name);
    }
    if (FAILED(hr))
    {
        ShowResult(false, ServiceCodeErrorText(hr));
        EndCall(request);
    }
}

HRESULT CodeDialer::AskToDial(const Request& request, PCWSTR place, const std::wstring& name)
{
    NoticeText text;
    text.Title = PhoneText(TextPhoneQuestion);
    text.Text = name.empty() ? PhoneText(TextSimShortcut, {place, request.Number.c_str()})
                             : PhoneText(TextSimShortcutName, {place, request.Number.c_str(), name.c_str()});
    text.Buttons[0] = PhoneText(TextCall);
    text.Buttons[1] = PhoneText(TextCancel);

    const Reference<Notice> notice(new Notice(text));
    notice.Object->Release();
    {
        Guard guard(m_lock);
        Replace(m_question, notice.Object);
        m_questionCall = request.CallId;
    }

    NoticeAnswer answer;
    const HRESULT shown = notice.Object->ShowAndWait(answer);
    {
        Guard guard(m_lock);
        if (m_question == notice.Object)
        {
            Replace(m_question, nullptr);
        }
    }
    if (FAILED(shown) || (answer.Button != 0))
    {
        EndCall(request);
        return S_OK;
    }

    Request call(request);
    const DialContext context = GetContext(request.Number.c_str());
    DialParser parser(context);
    DialAction action;
    const bool parsed = SUCCEEDED(parser.Parse(request.Number.c_str(), action)) && (action.Code == CodeDialString);
    const HRESULT hr = parsed ? DialString(call, action.Parameters[0], action.Parameters[1]) : DialNumber(call);
    if (FAILED(hr))
    {
        OldLineHost *host = GetHost();
        if (host != nullptr)
        {
            host->OperationComplete(hr, request.Operation);
            host->Release();
        }
    }
    return S_OK;
}

//
// DialQueue::ExecuteAction
//
HRESULT CodeDialer::Dial(const DWORD *callId, int options, LPCWSTR number, int callerId, LPCWSTR text, OPERATION op)
try
{
    if ((callId == nullptr) || (number == nullptr))
    {
        return E_INVALIDARG;
    }

    Request request = {*callId, options, number, callerId, (text != nullptr) ? text : L"", text != nullptr, op};
    if (m_numbers->IsEmergencyNumber(number))
    {
        return DialNumber(request);
    }

    const DialContext context = GetContext(number);
    DialParser parser(context);
    DialAction action;
    const HRESULT hr = parser.Parse(number, action);
    if (hr == E_ACCESSDENIED)
    {
        ShowResult(false, PhoneText(TextOnlyFromDialPad));
        return EndCallLater(request);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    if ((action.Code & CodeInCall) != 0)
    {
        if (!HasCall())
        {
            return DialNumber(request);
        }
        return FAILED(ExecuteInCallCode(action)) ? CannotDial : EndCallLater(request);
    }

    switch (action.Code)
    {
    case CodeDialString:
    {
        const bool isShort = (number[0] != 0) && ((number[1] == 0) || (number[2] == 0));
        const bool likeNumber = !HasCall() && (number[0] == L'1') && (number[1] != 0);
        if (isShort && !likeNumber && !context.Cdma && !IsUssdExclusion(number))
        {
            DialAction ussd = {};
            ussd.Code = CodeUssd;
            ussd.Operation = ServiceActivate;
            ussd.Count = 1;
            ussd.Parameters[0] = number;
            ussd.Original = number;
            ExecuteServiceCode(ussd);
            return EndCallLater(request);
        }
        return DialString(request, action.Parameters[0], action.Parameters[1]);
    }

    case CodeCallerId:
        if ((action.Count == 1) && ((action.Flags & ActionHasRest) != 0) &&
            ((action.Operation == ServiceActivate) || (action.Operation == ServiceDeactivate)))
        {
            //
            // *31#number and #31#number are calls that show or hide the own number.
            //
            request.CallerId = (action.Operation == ServiceActivate) ? 1 : 2;
            const std::wstring rest(action.Parameters[0]);
            DialParser restParser(context);
            const HRESULT parsed = restParser.Parse(rest.c_str(), action);
            if (FAILED(parsed) || (action.Code != CodeDialString))
            {
                return FAILED(parsed) ? parsed : CannotDial;
            }
            return DialString(request, action.Parameters[0], action.Parameters[1]);
        }
        break;

    case CodeSimPhoneBook:
    {
        if ((action.Operation != ServiceInterrogate) || (action.Count != 1))
        {
            break;
        }
        const std::wstring place(action.Parameters[0]);
        return RunLater([self = Reference<CodeDialer>(this), request, place] { self.Object->DialFromSim(request, place.c_str()); });
    }

    case CodePartner:
        return EndCallLater(request); // PalPartnerApp of desktop Windows did nothing with it

    case CodePersoUnlock: // needed an app of the phone
    case CodeNotRoaming:
        return CannotDial;
    }

    ExecuteServiceCode(action);
    return EndCallLater(request);
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// The user ends the call that waits for an answer about the SIM entry.
//
bool CodeDialer::End(DWORD callId, OPERATION op)
{
    Notice *question;
    {
        Guard guard(m_lock);
        if ((m_question == nullptr) || (m_questionCall != callId))
        {
            return false;
        }
        question = m_question;
        m_question = nullptr;
    }
    OldLineHost *host = GetHost();
    if (host != nullptr)
    {
        host->OperationComplete(S_OK, op);
        host->Release();
    }
    question->Dismiss(); // this ends the call, after the answer above
    question->Release();
    return true;
}

//
// Under the lock. Takes the old notice away.
//
void CodeDialer::Replace(Notice *& place, Notice *notice)
{
    if (notice != nullptr)
    {
        notice->AddRef();
    }
    if (place != nullptr)
    {
        place->Dismiss();
        place->Release();
    }
    place = notice;
}

//
// CallProgress::_ShowActionDialog, for service codes
//
void CodeDialer::ShowResult(bool waiting, const std::wstring& text)
{
    NoticeText content;
    content.Title = GetTitle();
    content.Text = waiting ? PhoneText(TextWaiting) : text;
    content.Buttons[0] = waiting ? PhoneText(TextCancel) : CloseText();

    const Reference<Notice> notice(new Notice(content));
    notice.Object->Release();
    {
        Guard guard(m_lock);
        if ((m_host == nullptr) || (waiting && (m_result != nullptr)))
        {
            return;
        }
        Replace(m_result, notice.Object);
    }
    RunLater([self = Reference<CodeDialer>(this), notice] {
        NoticeAnswer answer;
        notice.Object->ShowAndWait(answer);
        Guard guard(self.Object->m_lock);
        if (self.Object->m_result == notice.Object)
        {
            self.Object->Replace(self.Object->m_result, nullptr);
        }
    });
}

//
// CallProgress::_HandleUssdMessage
//
void CodeDialer::ShowUssd(bool waiting, bool answer, const std::wstring& text)
{
    NoticeText content;
    content.Title = GetTitle();
    content.Text = waiting ? PhoneText(TextWaiting) : text;
    content.Buttons[0] = waiting ? PhoneText(TextCancel) : CloseText();
    content.Buttons[1] = answer ? PhoneText(TextSend) : std::wstring();
    content.Sound = waiting ? nullptr : NoticeSound;
    content.Input = answer;

    const bool ended = !waiting && !answer && (text == SessionEnded);
    const bool automatic = ReadPhoneNumber(SettingsKey, L"AutoDismissUssdWaitingDialog", TRUE) != FALSE;

    const Reference<Notice> notice(new Notice(content));
    notice.Object->Release();
    {
        Guard guard(m_lock);
        if ((m_host == nullptr) || ((m_emergencyCall != 0) && (GetCallState(m_emergencyCall) != CallIdle)))
        {
            return;
        }
        if (ended)
        {
            if (automatic)
            {
                m_ussdEnded = !m_ussdWaiting;
            }
            if (automatic && m_ussdWaiting)
            {
                Replace(m_ussd, nullptr);
                m_ussdWaiting = false;
            }
            return;
        }

        const bool alreadyEnded = m_ussdEnded;
        m_ussdEnded = false;
        Replace(m_ussd, (waiting && alreadyEnded) ? nullptr : notice.Object);
        m_ussdWaiting = waiting && !alreadyEnded;
        if (waiting && alreadyEnded)
        {
            return;
        }
    }

    RunLater([self = Reference<CodeDialer>(this), notice, content] {
        Reference<Notice> current(notice);
        while (self.Object->AskUssd(current.Object))
        {
            //
            // Send was pressed without an answer: the same again
            //
            Notice *again = new Notice(content);
            Guard guard(self.Object->m_lock);
            if (self.Object->m_ussd != current.Object)
            {
                again->Release();
                return;
            }
            self.Object->Replace(self.Object->m_ussd, again);
            SafeRelease(current.Object);
            current.Object = again;
        }
    });
}

//
// Returns whether to ask once more.
//
bool CodeDialer::AskUssd(Notice *notice)
{
    NoticeAnswer answer;
    if (FAILED(notice->ShowAndWait(answer)))
    {
        answer.Button = -1;
    }
    else if ((answer.Button == 1) && answer.Input.empty())
    {
        return true;
    }

    bool active;
    {
        Guard guard(m_lock);
        active = m_host != nullptr;
        if (m_ussd == notice)
        {
            Replace(m_ussd, nullptr);
            m_ussdWaiting = false;
        }
    }
    if (active && (answer.Button == 1))
    {
        m_cellular->SendUssd2Data(answer.Input.c_str());
    }
    else if (active && (answer.Button == 0))
    {
        m_cellular->CancelUssd2Session();
    }
    return false;
}

void CodeDialer::StartTonesTimer()
{
    const PTP_TIMER timer = CreateThreadpoolTimer(TonesTimer, this, nullptr);
    if (timer == nullptr)
    {
        return;
    }
    AddRef();
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(PauseLength) * 10000;
    FILETIME time = {due.LowPart, static_cast<DWORD>(due.HighPart)};
    SetThreadpoolTimer(timer, &time, 0, 0);
}

void CALLBACK CodeDialer::TonesTimer(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER timer)
{
    CodeDialer *self = static_cast<CodeDialer *>(context);
    CloseThreadpoolTimer(timer);
    self->SendTones();
    self->Release();
}

void CodeDialer::SendTones()
{
    std::wstring tones;
    DWORD callId;
    OPERATION op;
    {
        Guard guard(m_lock);
        if (m_tones.empty() || (m_host == nullptr) || (GetCallState(m_tonesCall) != CallTalking))
        {
            m_tones.clear();
            return;
        }
        tones = m_tones.front();
        m_tones.erase(m_tones.begin());
        callId = m_tonesCall;
        if (tones.empty())
        {
            if (!m_tones.empty())
            {
                StartTonesTimer(); // two pauses in a row
            }
            return;
        }
        m_tonesOperation = max(m_tonesOperation, FirstTonesOperation) + 1;
        op = m_tonesOperation;
    }
    if (FAILED(m_line->SendDtmf(&callId, tones.c_str(), op)))
    {
        Guard guard(m_lock);
        m_tones.clear();
    }
}

bool CodeDialer::OnOperationComplete(OPERATION op)
{
    Guard guard(m_lock);
    if (op <= FirstTonesOperation)
    {
        return false;
    }
    if ((op == m_tonesOperation) && !m_tones.empty())
    {
        StartTonesTimer();
    }
    return true;
}

void CodeDialer::OnCallsChanged(const OldCallUpdate *updates, UINT count)
{
    Guard guard(m_lock);
    for (UINT i = 0; (updates != nullptr) && (i < count); i++)
    {
        OldCallUpdate& update = const_cast<OldCallUpdate&>(updates[i]);
        if ((CallFieldsOf(update) & CallHasState) == 0)
        {
            continue;
        }
        const DWORD id = CallIdOf(update);
        const DWORD state = CallStateOf(update);
        const DWORD oldState = GetCallState(id);

        for (size_t call = 0; call < m_calls.size(); call++)
        {
            if (m_calls[call].Id == id)
            {
                m_calls.erase(m_calls.begin() + call);
                break;
            }
        }
        if (state != CallIdle)
        {
            m_calls.push_back({id, state});
        }

        if (id == m_tonesCall)
        {
            if (state == CallIdle)
            {
                m_tones.clear();
            }
            else if ((state == CallTalking) && (oldState != CallTalking) && !m_tones.empty() &&
                     (m_tonesStarted != id))
            {
                m_tonesStarted = id;
                StartTonesTimer();
            }
        }
    }
}

void CodeDialer::OnLineStateChanged(bool serviceOn, DWORD technology)
{
    Guard guard(m_lock);
    m_serviceOn = serviceOn;
    m_technology = technology;
}

void CodeDialer::OnRegistrationInfoChanged(LPCWSTR operatorName, int registration)
{
    Guard guard(m_lock);
    m_operator = (operatorName != nullptr) ? operatorName : L"";
    m_registration = registration;
}

//
// PhoneController::_OnServiceCodeComplete and _ReportCommandResult
//
void CodeDialer::OnServiceCodeExecutionComplete(IUnknown *object, int show)
try
{
    ServiceCodeResult result;
    if (FAILED(ReadServiceCodeResult(object, result)) || ((result.Code & CodeSilent) != 0) ||
        !((show == 2) || ((show == 1) && FAILED(result.Error))))
    {
        return;
    }

    //
    // News about a call instead of a result. The service has no place for them any more.
    //
    switch (result.Code)
    {
    case 0x80354:
    case 0x80355:
    case 0x80F84:
    case 0x80F85:
        return;
    }

    if (result.Text.empty())
    {
        return;
    }
    if ((result.Code & CodeNetworkText) != 0)
    {
        ShowUssd(false, result.Answer, result.Text);
    }
    else
    {
        if ((m_progress != nullptr) && HasCall())
        {
            m_progress->OnServiceCodeResult();
        }
        ShowResult(false, result.Text);
    }
}
catch (const std::exception&)
{
}
