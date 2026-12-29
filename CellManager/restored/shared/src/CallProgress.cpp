/*++

Module Name:

    CallProgress.cpp

Abstract:

    Sounds and notices about calls, see CallProgress.h.

    One message of the original shows nothing here: that video calls are turned off. The setting
    has no place in the service any more. It is at least heard, as in the original. The questions about commands that the service
    does not have any more are in CallQuestions.cpp.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallProgress.h"
#include <algorithm>

namespace
{
const int EventError = 10;       // since 28000, until then 11
const int EventErrorBefore = 11; // since 28000 a text of the network, with 0 as value
const DWORD ListenRetry = 2000;

const DWORD EndedCallTime = 10000;
const DWORD DigitOn = 250;
const DWORD DigitOff = 150;
const DWORD NoOverride = 1000;
const DWORD LastCountry = 999;

const UINT64 CallHasState = 0x20;
const UINT64 CallHasReason = 0x40;

enum State : DWORD
{
    CallIncoming = 1,
    CallDialing = 2,
    CallIdle = 5,
    CallTransferring = 6
};

enum EndReason : DWORD
{
    ReasonBusy = 1,
    ReasonCongestion = 9,
    ReasonReorder = 23
};

//
// PH_ERROR
//
enum Error : DWORD
{
    ErrorCallFailed = 13,
    ErrorNoService = 18
};

//
// PH_MSG, as far as an error leads to one
//
enum Message : BYTE
{
    MessageCallDrop = 17,
    MessageNetworkDrop = 18,
    MessageAirplaneMode = 39,
    MessageSimPin = 44,
    MessageSimPuk = 53,
    MessageRoaming = 54,
    MessageVideoCallingOff = 64,
    MessageNothing = 79
};

const BYTE MessageOfError[] = {79, 17, 18, 21, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 35, 44, 37,
                               38, 39, 40, 41, 43, 79, 47, 48, 49, 79, 44, 50, 51, 54, 57, 58, 59,
                               60, 61, 62, 63, 64, 66, 67, 68, 70, 71, 72, 73, 74, 75, 76, 78, 77};
static_assert(sizeof(MessageOfError) == 51, "MessageOfError");

enum TextId : UINT
{
    TextCallFailed = 10073,
    TextOk = 10091,
    TextCancel = 10092,
    TextAirplaneMode = 10108,
    TextAirplaneModeQuestion = 10109,
    TextTurnOn = 10110,
    TextNotNow = 10111,
    TextRoaming = 50008,
    TextRoamingOff = 50009,
    TextRoamingSettings = 50010,
    TextRoamingOffTwoSims = 50024
};

struct MessageText
{
    BYTE Message;
    UINT Text;
};
const MessageText MessageTexts[] = {{32, 10074}, {35, 10074}, {37, 10081}, {38, 10082}, {40, 10078},
                                    {41, 10072}, {43, 10084}, {47, 10069}, {72, 50200}};

const BYTE SilentMessages[] = {21, 23, 24, 25, 26, 27, 28, 29, 30, 31, 48, 49, 50, 51, 57, 58, 59,
                               60, 61, 62, 63, 66, 67, 68, 70, 73, 74, 75, 76};
const BYTE CallDropMessages[] = {32, 35, 37, 38, 39, 40, 44, 47, 54, 64, 71, 72};

const WCHAR SoundCallDrop[] = L"ms-winsoundevent:calldrop";
const WCHAR SoundNetworkDrop[] = L"ms-winsoundevent:NetworkDrop";
const WCHAR SoundCongestion[] = L"ms-winsoundevent:congestion";
const WCHAR SoundReorder[] = L"ms-winsoundevent:Reorder";
const WCHAR SoundTransfer[] = L"ms-winsoundevent:TransferComplete";
const WCHAR SoundInCallBuzz[] = L"ms-winsoundevent:InCallBuzz";
const WCHAR SoundBusyCdma[] = L"ms-winsoundevent:busycdma";
const WCHAR SoundCallWaiting[] = L"ms-winsoundevent:callwaiting";
const WCHAR SoundPingRing[] = L"ms-winsoundevent:PingRing";
const WCHAR SoundPip[] = L"ms-winsoundevent:Pip";

enum ToneNotification
{
    NotifyStopSound = 1,
    NotifyDigit = 2,
    NotifyStopDigit = 3,
    NotifyDigits = 4,
    NotifyRingback = 5,
    NotifyReorder = 6,
    NotifyBusyCdma = 7,
    NotifyCallWaiting = 8,
    NotifyPingRing = 9,
    NotifyPip = 10
};

template <size_t Count>
bool Contains(const BYTE (&messages)[Count], BYTE message)
{
    return std::find(messages, messages + Count, message) != messages + Count;
}

//
// As far as it is needed, see CodeDialer.cpp
//
struct CellularComponentInfo
{
    BYTE Reserved[108];
    WCHAR SimId[16];
    BYTE Rest[128];
};

const DWORD& FieldOf(const OldCallUpdate& update, size_t offset)
{
    return *reinterpret_cast<const DWORD *>(update.Data + offset);
}
}

CallProgress::CallProgress()
    : m_stop(CreateEventW(nullptr, TRUE, FALSE, nullptr)), m_events(new TonePlayer),
      m_tones(new TonePlayer), m_digits(m_tones), m_clearTimer(CreateThreadpoolTimer(ClearTimer, this, nullptr))
{
    InitializeCriticalSection(&m_lock);
}

CallProgress::~CallProgress()
{
    if (m_clearTimer != nullptr)
    {
        SetThreadpoolTimer(m_clearTimer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(m_clearTimer, TRUE);
        CloseThreadpoolTimer(m_clearTimer);
    }
    m_digits.Stop();
    m_tones->Release();
    m_events->Release();
    if (m_stop != nullptr)
    {
        CloseHandle(m_stop);
    }
    DeleteCriticalSection(&m_lock);
}

HRESULT CallProgress::Start()
{
    if ((m_stop == nullptr) || (m_clearTimer == nullptr))
    {
        return E_OUTOFMEMORY;
    }
    AddRef();
    const HANDLE thread = CreateThread(nullptr, 0, ListenThread, this, 0, nullptr);
    if (thread == nullptr)
    {
        const DWORD error = GetLastError();
        Release();
        return HRESULT_FROM_WIN32(error);
    }
    CloseHandle(thread);
    return S_OK;
}

//
// The service ends its factories one after another, so this does not wait for the listener.
//
void CallProgress::Shutdown()
{
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return;
        }
        m_stopped = true;
        m_calls.clear();
        for (Notice *notice : m_notices)
        {
            notice->Dismiss();
        }
    }
    if (m_stop != nullptr)
    {
        SetEvent(m_stop);
    }
    m_digits.Stop();
    m_events->Cancel();
    m_tones->Cancel();
}

DWORD WINAPI CallProgress::ListenThread(void *context)
{
    CallProgress *self = static_cast<CallProgress *>(context);
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    self->Listen();
    self->Release();
    if (SUCCEEDED(hr))
    {
        CoUninitialize();
    }
    return 0;
}

//
// The service makes its lines before it answers, so the first tries can fail.
//
bool ListenForPhoneEvents(HANDLE stop, PhoneListenerCallback callback, const int *events, UINT count,
                          ULONG_PTR context)
{
    void *listener = nullptr;
    HRESULT hr = AddPhoneListener(callback, events, count, context, &listener);
    while (FAILED(hr) && (WaitForSingleObject(stop, ListenRetry) == WAIT_TIMEOUT))
    {
        hr = AddPhoneListener(callback, events, count, context, &listener);
    }
    if (FAILED(hr))
    {
        return true;
    }
    WaitForSingleObject(stop, INFINITE);
    return SUCCEEDED(RemovePhoneListener(listener));
}

void CallProgress::Listen()
{
    static const int events[] = {EventError, EventErrorBefore};

    AddRef(); // for the listener
    if (ListenForPhoneEvents(m_stop, OnPhoneEvent, events, ARRAYSIZE(events), reinterpret_cast<ULONG_PTR>(this)))
    {
        Release();
    }
}

int CALLBACK CallProgress::OnPhoneEvent(void *, ULONG_PTR context, const PhoneNotifyData *data)
try
{
    if ((data == nullptr) || (data->Value == 0))
    {
        return 0;
    }
    CallProgress *self = reinterpret_cast<CallProgress *>(context);
    if (WaitForSingleObject(self->m_stop, 0) == WAIT_TIMEOUT)
    {
        self->ProcessError(data->Line, data->Value);
    }
    return 0;
}
catch (const std::exception&)
{
    return 0;
}

//
// Under the lock
//
CallProgress::Line& CallProgress::FindLine(const GUID& id)
{
    for (Line& line : m_lines)
    {
        if (line.Id == id)
        {
            return line;
        }
    }
    m_lines.push_back({id, true, 0, {}});
    return m_lines.back();
}

CallProgress::Call *CallProgress::FindCall(DWORD id)
{
    for (Call& call : m_calls)
    {
        if (call.Id == id)
        {
            return &call;
        }
    }
    return nullptr;
}

void CallProgress::OnLineState(const GUID& line, bool serviceOn)
try
{
    Lock lock(m_lock);
    FindLine(line).ServiceOn = serviceOn;
}
catch (const std::exception&)
{
}

void CallProgress::OnLineCountry(const GUID& line, OldCellularLine *cellular, DWORD country)
try
{
    {
        Lock lock(m_lock);
        FindLine(line).Country = country;
    }

    if (cellular == nullptr)
    {
        return;
    }

    //
    // Not at once, the line is just calling here.
    //
    RunLater([self = Reference<CallProgress>(this), modem = Reference<OldCellularLine>(cellular), line] {
        CellularComponentInfo info = {};
        if (SUCCEEDED(modem.Object->GetCellularApiComponentInfo(&info)))
        {
            Lock lock(self.Object->m_lock);
            for (Line& known : self.Object->m_lines) // it can be gone again
            {
                if (known.Id == line)
                {
                    known.SimId.assign(info.SimId, wcsnlen(info.SimId, ARRAYSIZE(info.SimId)));
                }
            }
        }
    });
}
catch (const std::exception&)
{
}

void CallProgress::OnLineGone(const GUID& line)
try
{
    Lock lock(m_lock);
    m_lines.erase(std::remove_if(m_lines.begin(), m_lines.end(), [&](const Line& known) { return known.Id == line; }),
                  m_lines.end());
    m_calls.erase(std::remove_if(m_calls.begin(), m_calls.end(), [&](const Call& call) { return call.Line == line; }),
                  m_calls.end());
    CheckEndTone();
}
catch (const std::exception&)
{
}

//
// _GetLocalized3GPPInCallTone, under the lock
//
std::wstring CallProgress::CountryToneFor(const GUID& id, CountryTone tone)
{
    const auto line = std::find_if(m_lines.begin(), m_lines.end(), [&](const Line& known) { return known.Id == id; });
    if ((line == m_lines.end()) || (line->Country < 1) || (line->Country > LastCountry))
    {
        return CountryToneName(tone, 0);
    }
    if (!line->SimId.empty())
    {
        PCWSTR name = (tone == ToneBusy) ? L"MccOverrideForBusyTone" : L"MccOverrideForRingbackTone";
        const DWORD other = ReadPhoneNumber((SimSettingsKey + line->SimId).c_str(), name, NoOverride);
        if ((other >= 1) && (other <= LastCountry))
        {
            return CountryToneName(tone, other);
        }
    }
    return CountryToneName(tone, line->Country);
}

std::wstring CallProgress::EndToneFor(const Call& call)
{
    if (call.State == CallIdle)
    {
        switch (call.Reason)
        {
        case ReasonBusy:
            return CountryToneFor(call.Line, ToneBusy);
        case ReasonCongestion:
            return SoundCongestion;
        case ReasonReorder:
            return SoundReorder;
        }
    }
    return CountryToneName(ToneBusy, 0);
}

//
// _OnCallCountsChanged, under the lock. The tone lasts as long as the service kept a call that
// ended this way: ten seconds, or until there is another call.
//
void CallProgress::CheckEndTone()
{
    const auto isNew = [](const Call& call) { return (call.State == CallIncoming) || (call.State == CallDialing); };
    const bool another = std::any_of(m_calls.begin(), m_calls.end(), isNew);
    const ULONGLONG now = GetTickCount64();
    ULONGLONG next = MAXULONGLONG;

    m_calls.erase(std::remove_if(m_calls.begin(), m_calls.end(),
                                 [&](const Call& call) {
                                     return (call.State == CallIdle) &&
                                            (another || (call.Reason == 0) || (now >= call.ClearAt));
                                 }),
                  m_calls.end());

    bool ended = false;
    for (const Call& call : m_calls)
    {
        if (call.State == CallIdle)
        {
            ended = true;
            next = min(next, call.ClearAt);
        }
    }

    if (ended)
    {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(next - now) * 10000;
        FILETIME time = {due.LowPart, static_cast<DWORD>(due.HighPart)};
        SetThreadpoolTimer(m_clearTimer, &time, 0, 0);
        if (!m_endTone)
        {
            m_endTone = true;
            m_events->PlayEventSound(EndToneFor(m_calls.front()).c_str());
        }
    }
    else if (m_endTone)
    {
        m_endTone = false;
        m_events->Cancel();
    }
}

void CALLBACK CallProgress::ClearTimer(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    CallProgress *self = static_cast<CallProgress *>(context);
    try
    {
        Lock lock(self->m_lock);
        self->CheckEndTone();
    }
    catch (const std::exception&)
    {
    }
}

void CallProgress::OnCallsChanged(const GUID& line, const OldCallUpdate *updates, UINT count)
try
{
    bool allEnded;
    {
        Lock lock(m_lock);
        if (m_stopped)
        {
            return;
        }

        const auto isTransferring = [](const Call& call) { return call.State == CallTransferring; };
        const auto transferring = std::count_if(m_calls.begin(), m_calls.end(), isTransferring);

        for (UINT i = 0; (updates != nullptr) && (i < count); i++)
        {
            const OldCallUpdate& update = updates[i];
            const UINT64 fields = *reinterpret_cast<const UINT64 *>(update.Data + 8);
            if ((fields & CallHasState) == 0)
            {
                continue;
            }
            const DWORD id = FieldOf(update, 0);
            const DWORD state = FieldOf(update, 760);
            Call *call = FindCall(id);
            if (call == nullptr)
            {
                m_calls.push_back({id, line, 0, 0, false, 0});
                call = &m_calls.back();
            }
            if ((state == CallIdle) && (call->State != CallIdle))
            {
                const DWORD reason = ((fields & CallHasReason) != 0) ? FieldOf(update, 764) : 0;
                const bool audible =
                    (reason == ReasonBusy) || (reason == ReasonCongestion) || (reason == ReasonReorder);
                call->Reason = (audible && !call->EndedHere) ? reason : 0;
                call->ClearAt = GetTickCount64() + EndedCallTime;
            }
            call->State = state;
        }

        CheckEndTone();
        if (std::count_if(m_calls.begin(), m_calls.end(), isTransferring) < transferring)
        {
            m_events->PlayEventSound(SoundTransfer);
        }
        allEnded = std::all_of(m_calls.begin(), m_calls.end(), [](const Call& call) { return call.State == CallIdle; });
    }
    if (allEnded)
    {
        m_digits.Stop();
    }
}
catch (const std::exception&)
{
}

void CallProgress::OnEnd(DWORD callId)
try
{
    Lock lock(m_lock);
    Call *call = FindCall(callId);
    if (call == nullptr)
    {
        return;
    }
    call->EndedHere = true;
    if (call->State == CallIdle)
    {
        call->Reason = 0;
        CheckEndTone();
    }
}
catch (const std::exception&)
{
}

void CallProgress::OnServiceCodeResult()
try
{
    m_events->PlayEventSound(SoundInCallBuzz);
}
catch (const std::exception&)
{
}

HRESULT CallProgress::OnToneNotification(const GUID& line, int type, PCWSTR digits, DWORD on, DWORD off)
try
{
    m_digits.Stop();
    switch (type)
    {
    case NotifyStopSound:
    case NotifyStopDigit:
        return m_tones->Cancel();
    case NotifyDigit:
        return (digits != nullptr) ? m_tones->PlayDtmf(digits[0]) : E_POINTER;
    case NotifyDigits:
        return m_digits.Play(digits, (on != 0) ? on : DigitOn, (off != 0) ? off : DigitOff);
    case NotifyRingback:
    {
        std::wstring tone;
        {
            Lock lock(m_lock);
            tone = CountryToneFor(line, ToneRingback);
        }
        return m_tones->PlayEventSound(tone.c_str());
    }
    case NotifyReorder:
        return m_tones->PlayEventSound(SoundReorder);
    case NotifyBusyCdma:
        return m_tones->PlayEventSound(SoundBusyCdma);
    case NotifyCallWaiting:
        return m_tones->PlayEventSound(SoundCallWaiting);
    case NotifyPingRing:
        return m_tones->PlayEventSound(SoundPingRing);
    case NotifyPip:
        return m_tones->PlayEventSound(SoundPip);
    default:
        return S_OK;
    }
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

//
// OnError and _HandlePhoneMessage
//
void CallProgress::ProcessError(const GUID& line, DWORD error)
{
    //
    // The service would name the missing network as the reason, but believes that the line is in
    // service, see OnLineStateChanged in LineHost.h. These are the errors it looked at.
    //
    bool serviceOn = true;
    {
        Lock lock(m_lock);
        for (const Line& known : m_lines) // the line can belong to another factory
        {
            if (known.Id == line)
            {
                serviceOn = known.ServiceOn;
            }
        }
    }
    if (!serviceOn && ((error == ErrorCallFailed) || ((error >= 14) && (error <= 17)) || (error == 19) ||
                       (error == 23)))
    {
        error = ErrorNoService;
    }

    const BYTE message = (error < ARRAYSIZE(MessageOfError)) ? MessageOfError[error] : MessageNothing;
    if ((message == MessageNothing) || Contains(SilentMessages, message))
    {
        return;
    }
    if (message == MessageNetworkDrop)
    {
        m_events->PlayEventSound(SoundNetworkDrop);
        return;
    }
    if ((message == MessageCallDrop) || Contains(CallDropMessages, message))
    {
        m_events->PlayEventSound(SoundCallDrop);
    }
    if (message != MessageCallDrop)
    {
        RunLater([self = Reference<CallProgress>(this), message] { self.Object->ShowMessage(message); });
    }
}

//
// The place is where the notice is known while it is shown. A second one there is not shown.
//
HRESULT CallProgress::Ask(const NoticeText& text, NoticeAnswer& answer, Notice **place)
{
    const Reference<Notice> notice(new Notice(text));
    notice.Object->Release();
    {
        Lock lock(m_lock);
        if (m_stopped || ((place != nullptr) && (*place != nullptr)))
        {
            return E_ABORT;
        }
        m_notices.push_back(notice.Object);
        if (place != nullptr)
        {
            *place = notice.Object;
        }
    }
    const HRESULT hr = notice.Object->ShowAndWait(answer);
    {
        Lock lock(m_lock);
        m_notices.erase(std::find(m_notices.begin(), m_notices.end(), notice.Object));
        if (place != nullptr)
        {
            *place = nullptr;
        }
    }
    return hr;
}

//
// _ShowActionDialog
//
void CallProgress::ShowMessage(DWORD message)
{
    if (message == MessageAirplaneMode)
    {
        AskAirplaneMode();
        return;
    }
    if (message == MessageRoaming)
    {
        ShowRoaming();
        return;
    }
    if ((message == MessageSimPin) || (message == MessageSimPuk))
    {
        g_requestSimPinPrompt();
        return;
    }

    for (const MessageText& known : MessageTexts)
    {
        if (known.Message == message)
        {
            NoticeText text;
            text.Title = PhoneText(TextCallFailed);
            text.Text = PhoneText(known.Text);
            text.Buttons[0] = PhoneText(TextOk);
            NoticeAnswer answer;
            Ask(text, answer);
            return;
        }
    }
}

//
// _DisableAirplaneModeWithPrompt
//
void CallProgress::AskAirplaneMode()
{
    if (!StartPrompt())
    {
        return;
    }

    NoticeText text;
    text.Title = PhoneText(TextAirplaneMode);
    text.Text = PhoneText(TextAirplaneModeQuestion);
    text.Buttons[0] = PhoneText(TextTurnOn);
    text.Buttons[1] = PhoneText(TextNotNow);
    NoticeAnswer answer;
    const HRESULT hr = Ask(text, answer);
    EndPrompt();
    if (SUCCEEDED(hr) && (answer.Button == 0))
    {
        TurnOffAirplaneMode();
    }
}

void CallProgress::ShowRoaming()
{
    bool twoSims;
    {
        Lock lock(m_lock);
        twoSims = m_lines.size() > 1;
    }

    NoticeText text;
    text.Title = PhoneText(TextRoaming);
    text.Text = PhoneText(twoSims ? TextRoamingOffTwoSims : TextRoamingOff);
    text.Buttons[0] = PhoneText(TextRoamingSettings);
    text.Buttons[1] = PhoneText(TextCancel);
    text.Link = L"ms-settings:network-cellular";
    NoticeAnswer answer;
    Ask(text, answer);
}
