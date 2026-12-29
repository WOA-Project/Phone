/*++

Module Name:

    CallHistory.cpp

Abstract:

    Writes the calls of lines to the call history, see CallHistory.h.

    An entry is made once it is known when the call was answered, or when it is over, and
    completed at its end. A call that came in and was never answered is a missed one.

    Not here, because nothing outside the service can know or do it:

    - Setting the number of missed calls back. The service still has the function for it, and it
      only returns an error. Apps can mark calls as seen in the store themselves.
    - The kind of a caller, his place and the source of his name. They come from CallAnnotations
      and from apps for caller ID.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallHistory.h"
#include "DialCodes.h"
#include <algorithm>
#include <utility>

namespace
{
//
// Fields of a call in the updates of a line
//
const UINT64 CallHasConference = 0x1;
const UINT64 CallHasActions = 0x2;
const UINT64 CallHasNetworkName = 0x4;
const UINT64 CallHasNumber = 0x8;
const UINT64 CallHasNumberText = 0x10;
const UINT64 CallHasState = 0x20;
const UINT64 CallHasDirection = 0x80;
const UINT64 CallHasPresentation = 0x100;
const UINT64 CallHasType = 0x2000;
const UINT64 CallHasConnectTime = 0x20000;
const UINT64 CallHasCause = 0x80000000;
const UINT64 CallHasVideo = 0x800000000;
const UINT64 CallHasReceivedText = 0x2000000000000;

const size_t OffsetConference = 16;
const size_t OffsetActions = 20;
const size_t OffsetNetworkName = 24;
const size_t OffsetNumber = 184;
const size_t OffsetNumberText = 312;
const size_t OffsetState = 760;
const size_t OffsetDirection = 768;
const size_t OffsetPresentation = 772;
const size_t OffsetConnectTime = 780;
const size_t OffsetType = 2352;
const size_t OffsetVideo = 2544;
const size_t OffsetCause = 2568;
const size_t OffsetReceivedText = 3614;
const size_t OffsetReceivedCount = 3872;

const size_t NetworkNameSize = 80;
const size_t NumberSize = 64;
const size_t OperatorSize = 7;
const size_t ReceivedTextSize = 129;
const size_t SentTextSize = 10;

const size_t ConfigLineName = 1312;
const size_t ConfigLineNameSize = 128;
const size_t ConfigVoicemailNumber = 2604;
const size_t ConfigVoicemailNumberSize = 64;

const DWORD LineHasHistory = 4;
const DWORD LineHasQuietHours = 0x80; // name not known

enum State : DWORD
{
    CallIncoming = 1,
    CallDialing = 2,
    CallIdle = 5,
    CallTransferring = 6
};

enum Direction : DWORD
{
    DirectionIncoming = 1,
    DirectionOutgoing = 2
};

enum Presentation : DWORD
{
    PresentationHidden = 1,
    PresentationAllowed = 2
};

enum CallType : DWORD
{
    TypeVideo = 1,
    TypeRealTimeText = 2
};

const UINT TextEmergencyNumber = 10059;
const UINT TextVoicemail = 10060;
const int AccessWrite = 1;
const WCHAR Backspace = 8;

using FormatNumberFunction = HRESULT(STDAPICALLTYPE *)(PCWSTR number, PWSTR formatted, size_t size);
using CompareNumbersFunction = BOOL(STDAPICALLTYPE *)(PCWSTR first, PCWSTR second, BOOL withTones);
using GetDialableFunction = HRESULT(STDAPICALLTYPE *)(PCWSTR number, PWSTR *dialable);
using StripNumberFunction = HRESULT(STDAPICALLTYPE *)(DWORD charset, PWSTR number);
using IsCauseKnownFunction = HRESULT(STDAPICALLTYPE *)(PCWSTR provider, DWORD cause, LANGID language, BOOL *known);
using GetSettingFunction = HRESULT(STDAPICALLTYPE *)(int *value);

const DWORD& FieldOf(const OldCallUpdate& update, size_t offset)
{
    return *reinterpret_cast<const DWORD *>(update.Data + offset);
}

std::wstring TextOf(const BYTE *data, size_t offset, size_t size)
{
    const auto text = reinterpret_cast<PCWSTR>(data + offset);
    return std::wstring(text, wcsnlen(text, size - 1));
}

bool IsZero(const FILETIME& time)
{
    return (time.dwLowDateTime | time.dwHighDateTime) == 0;
}

//
// As the user would write it in an international way
//
std::wstring FormatNumber(const std::wstring& number)
{
    static const auto format = PhoneUtilFunction<FormatNumberFunction>("Phone_FmtText_GlobalFormat");
    WCHAR formatted[NumberSize] = {};
    if ((format == nullptr) || number.empty() || FAILED(format(number.c_str(), formatted, ARRAYSIZE(formatted))) ||
        (formatted[0] == 0))
    {
        return number;
    }
    return formatted;
}

bool IsSameNumber(const std::wstring& first, const std::wstring& second)
{
    static const auto compare = PhoneUtilFunction<CompareNumbersFunction>("ComparePhoneNumbers");
    return !first.empty() && !second.empty() && (compare != nullptr) &&
           (compare(first.c_str(), second.c_str(), FALSE) != FALSE);
}

//
// IsIncomingDisplayNumberValid: is there anything in it that can be dialled?
//
bool IsUsableNumber(const std::wstring& number)
{
    static const auto getDialable = PhoneUtilFunction<GetDialableFunction>("GetDialableNumber");
    static const auto strip =
        PhoneUtilFunction<StripNumberFunction>("ValidPhoneNumberInplaceStripInvalidCharacters");
    PWSTR dialable = nullptr;
    if (number.empty() || (getDialable == nullptr) || (strip == nullptr) ||
        FAILED(getDialable(number.c_str(), &dialable)) || (dialable == nullptr))
    {
        return false;
    }
    const bool usable = SUCCEEDED(strip(1, dialable)) && (*dialable != 0);
    LocalFree(dialable);
    return usable;
}

bool IsCauseKnown(const std::wstring& provider, DWORD cause)
{
    static const auto isKnown = PhoneUtilFunction<IsCauseKnownFunction>("CauseCode_IsCodeRegistered");
    BOOL known = FALSE;
    return (isKnown != nullptr) && SUCCEEDED(isKnown(provider.c_str(), cause, GetUserDefaultLangID(), &known)) &&
           (known != FALSE);
}

//
// In a CDMA network a call counts from the moment the other side answers, which the line only
// learns later.
//
bool AdjustsCdmaCallTime()
{
    static const auto getSetting = PhoneUtilFunction<GetSettingFunction>("GetAdjustCDMACallTimeSetting");
    int value = 0;
    return (getSetting != nullptr) && SUCCEEDED(getSetting(&value)) && (value != 0);
}

bool IsNotLogged(const std::wstring& number)
{
    const std::wstring list = L';' + ReadPhoneText(SettingsKey, L"NoLogNumberList") + L';';
    return !number.empty() && (list.find(L';' + number + L';') != std::wstring::npos);
}

//
// CallHistoryItemWriter::_WriteRTTTextToStream: adds to a text. A backspace takes one character
// away again.
//
HRESULT WriteText(IStream *stream, const std::wstring& text, size_t size)
{
    if (text.size() > size - 1)
    {
        return E_INVALIDARG;
    }
    HRESULT hr = stream->Seek({}, STREAM_SEEK_END, nullptr);
    if (FAILED(hr))
    {
        return hr;
    }

    ULONG written = 0;
    if (text.find(Backspace) == std::wstring::npos)
    {
        hr = stream->Write(text.c_str(), static_cast<ULONG>(text.size() * sizeof(WCHAR)), &written);
        return SUCCEEDED(hr) ? stream->Commit(STGC_DEFAULT) : hr;
    }
    for (const WCHAR character : text)
    {
        if (character != Backspace)
        {
            hr = stream->Write(&character, sizeof(character), &written);
        }
        else
        {
            ULARGE_INTEGER position = {};
            hr = stream->Seek({}, STREAM_SEEK_CUR, &position);
            if (SUCCEEDED(hr) && (position.QuadPart >= sizeof(WCHAR)))
            {
                position.QuadPart -= sizeof(WCHAR);
                hr = stream->SetSize(position);
                if (SUCCEEDED(hr))
                {
                    hr = stream->Seek({}, STREAM_SEEK_END, nullptr);
                }
            }
        }
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return stream->Commit(STGC_DEFAULT);
}
}

//
// Which call an answer of the store is for
//
struct __declspec(uuid("3eca0d8e-aeb0-4cc9-98c0-f3c7221a3abf")) HistoryContext : public Object<IUnknown>
{
    const DWORD CallId;
    const int Operation;

    HistoryContext(DWORD callId, int operation) : CallId(callId), Operation(operation)
    {
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if ((object != nullptr) && (iid == __uuidof(HistoryContext)))
        {
            *object = this;
            AddRef();
            return S_OK;
        }
        return Object<IUnknown>::QueryInterface(iid, object);
    }
};

class CallHistory::Callback final : public Object<HistoryCallback>, public HistoryTask
{
    CRITICAL_SECTION m_lock;
    CallHistory *m_history; // until Stop
    GUID m_task = {};

    ~Callback()
    {
        DeleteCriticalSection(&m_lock);
    }

public:
    explicit Callback(CallHistory *history) : m_history(history)
    {
        InitializeCriticalSection(&m_lock);
        CoCreateGuid(&m_task);
    }

    void Stop()
    {
        Lock lock(m_lock);
        m_history = nullptr;
    }

    STDMETHODIMP QueryInterface(REFIID iid, void **object) override
    {
        if (object == nullptr)
        {
            return E_POINTER;
        }
        if (iid == __uuidof(HistoryTask))
        {
            *object = static_cast<HistoryTask *>(this);
        }
        else if ((iid == __uuidof(IUnknown)) || (iid == __uuidof(HistoryCallback)))
        {
            *object = static_cast<HistoryCallback *>(this);
        }
        else
        {
            *object = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return Object<HistoryCallback>::AddRef();
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        return Object<HistoryCallback>::Release();
    }

    STDMETHODIMP_(GUID) GetTaskID() override
    {
        return m_task;
    }

    STDMETHODIMP Invoke(HistoryResult *result, IUnknown *context) override
    {
        HistoryContext *own = nullptr;
        if ((result == nullptr) || (context == nullptr) ||
            FAILED(context->QueryInterface(__uuidof(HistoryContext), reinterpret_cast<void **>(&own))))
        {
            return E_INVALIDARG;
        }
        const DWORD callId = own->CallId;
        const auto operation = static_cast<EntryState>(own->Operation);
        own->Release();

        Lock lock(m_lock);
        if (m_history != nullptr)
        {
            m_history->Later([history = m_history, answer = Reference<HistoryResult>(result), callId, operation] {
                history->OnWritten(answer.Object, callId, operation);
            });
        }
        return S_OK;
    }
};

CallHistory::CallHistory(SpecialNumberList *numbers, bool onlyHidden)
    : m_queue(new WorkQueue), m_lookups(new WorkQueue), m_numbers(numbers), m_quietHours(new QuietHours),
      m_onlyHidden(onlyHidden), m_callback(new Callback(this))
{
    m_numbers->AddRef();
}

CallHistory::~CallHistory()
{
    if (m_callback != nullptr)
    {
        m_callback->Stop();
    }
    SafeRelease(m_callback);
    SafeRelease(m_session);
    SafeRelease(m_store);
    m_quietHours->Release();
    m_numbers->Release();
    m_lookups->Release();
    m_queue->Release();
}

//
// Runs a function in turn. The object lives until then.
//
template <class Function>
void CallHistory::Later(Function&& function)
{
    m_queue->AddFunction(
        [self = Reference<CallHistory>(this), call = std::decay_t<Function>(std::forward<Function>(function))]() mutable {
            if (self.Object->m_stopped)
            {
                return;
            }
            try
            {
                call();
            }
            catch (const std::exception&)
            {
            }
        });
}

HRESULT CallHistory::Start()
{
    m_quietHours->Start(); // without it every call rings
    return WatchHistoryStore(OnStoreReady, this, &m_watch);
}

void CallHistory::OnStoreReady(void *context, UINT64 user)
{
    const auto self = static_cast<CallHistory *>(context);
    self->Later([self, user] { self->Open(user); });
}

//
// Answers that are on their way get no object any more after this.
//
void CallHistory::Shutdown()
{
    if (m_watch != nullptr)
    {
        UnwatchHistoryStore(m_watch);
        m_watch = nullptr;
    }
    m_quietHours->Shutdown();
    m_callback->Stop();
    Later([this] {
        m_stopped = true;
        CancelHistoryTask(m_callback->GetTaskID());
        Close();
        m_calls.clear();
        m_lines.clear();
        m_watchers.clear();
    });
}

//
// _RefreshCallHistorySession. A user that signs in replaces the one before.
//
void CallHistory::Open(UINT64 user)
{
    HistoryDataSession *store = nullptr;
    HistorySession *session = nullptr;
    HRESULT hr = OpenHistoryStore(user, &store);
    if (SUCCEEDED(hr) && (store != nullptr))
    {
        hr = store->GetCallHistorySession(nullptr, &session);
        if (SUCCEEDED(hr) && (session != nullptr))
        {
            Close();
            m_store = store;
            m_session = session;
            return;
        }
        store->Release();
    }
}

void CallHistory::Close()
{
    SafeRelease(m_session);
    if (m_store != nullptr)
    {
        m_store->DisconnectSession();
        SafeRelease(m_store);
    }
}

CallHistory::Line& CallHistory::FindLine(const GUID& id)
{
    const auto found = std::find_if(m_lines.begin(), m_lines.end(), [&id](const Line& line) { return line.Id == id; });
    if (found != m_lines.end())
    {
        return *found;
    }
    m_lines.push_back({id});
    return m_lines.back();
}

CallHistory::Call *CallHistory::FindCall(DWORD id)
{
    const auto found =
        std::find_if(m_calls.begin(), m_calls.end(), [id](const auto& call) { return call->Id == id; });
    return (found != m_calls.end()) ? found->get() : nullptr;
}

CallHistory::Call& CallHistory::AddCall(const GUID& line, DWORD id)
{
    Call *call = FindCall(id);
    if (call == nullptr)
    {
        m_calls.push_back(std::make_unique<Call>());
        call = m_calls.back().get();
        call->Id = id;
        call->Line = line;
        GetSystemTimeAsFileTime(&call->Created);
    }
    return *call;
}

//
// What a line reports. None of these waits.
//
void CallHistory::OnLineState(const GUID& line, DWORD flags)
try
{
    Later([this, line, flags] { FindLine(line).Flags = flags; });
}
catch (const std::exception&)
{
}

void CallHistory::OnLineConfiguration(const GUID& line, const OldLineConfig& config)
try
{
    const DWORD fields = config.Fields();
    if (!(fields & (OldLineConfig::LineName | OldLineConfig::VoicemailNumber)))
    {
        return;
    }

    //
    // The provider owns the packet. Copy just the reported strings before
    // queuing the update, then merge them on the history worker.
    //
    std::wstring name;
    std::wstring voicemail;

    if (fields & OldLineConfig::LineName)
    {
        name = TextOf(config.Data, ConfigLineName, ConfigLineNameSize);
    }
    if (fields & OldLineConfig::VoicemailNumber)
    {
        voicemail = TextOf(config.Data, ConfigVoicemailNumber, ConfigVoicemailNumberSize);
    }

    Later([this, line, fields, name = std::move(name), voicemail = std::move(voicemail)]() mutable {
        Line& own = FindLine(line);
        if (fields & OldLineConfig::LineName)
        {
            own.Name.swap(name);
        }
        if (fields & OldLineConfig::VoicemailNumber)
        {
            own.VoicemailNumber.swap(voicemail);
        }
    });
}
catch (const std::exception&)
{
}

void CallHistory::OnLineOperator(const GUID& line, PCWSTR number)
try
{
    Later([this, line, name = std::wstring((number != nullptr) ? number : L"")] { FindLine(line).Operator = name; });
}
catch (const std::exception&)
{
}

void CallHistory::OnLineGone(const GUID& line)
try
{
    Later([this, line] {
        m_lines.erase(std::remove_if(m_lines.begin(), m_lines.end(), [&line](const Line& own) { return own.Id == line; }),
                      m_lines.end());
    });
}
catch (const std::exception&)
{
}

void CallHistory::AddWatcher(CallWatcher *watcher)
{
    Later([this, watcher = Microsoft::WRL::ComPtr<CallWatcher>(watcher)] { m_watchers.push_back(watcher); });
}

void CallHistory::TellWatchers(bool changed)
{
    if (m_watchers.empty())
    {
        return;
    }
    std::vector<KnownCall> calls;
    for (const auto& call : m_calls)
    {
        calls.push_back({call->Id, call->Conference, call->Line, call->State, call->Direction, call->Connected,
                         call->Name, call->Number, call->Actions, call->Type, call->Video});
    }
    for (const auto& watcher : m_watchers)
    {
        watcher->OnCalls(calls, changed);
    }
}

void CallHistory::SetCallerSink(const GUID& line, CallerSink *sink)
try
{
    Later([this, line, callers = Microsoft::WRL::ComPtr<CallerSink>(sink)] { FindLine(line).Callers = callers; });
}
catch (const std::exception&)
{
}

//
// PhoneController::_CreateOutgoingCall: the line may leave out the number of a call the user
// makes, so it is taken from what was dialled.
//
void CallHistory::OnDial(const GUID& line, DWORD callId, PCWSTR number)
try
{
    Later([this, line, callId, dialled = std::wstring((number != nullptr) ? number : L"")] {
        Call& call = AddCall(line, callId);
        call.State = CallDialing;
        call.Direction = DirectionOutgoing;
        call.Presentation = PresentationAllowed;
        call.HasPresentation = true;
        call.Dialed = dialled.substr(0, NumberSize - 1);
        call.Number = FormatNumber(call.Dialed);
        ApplyNumber(call);
        StartLookup(call);
        Process(call);
        Forget();
    });
}
catch (const std::exception&)
{
}

void CallHistory::OnDialFailed(DWORD callId)
try
{
    Later([this, callId] {
        Call *call = FindCall(callId);
        if (call != nullptr)
        {
            call->State = CallIdle;
            GetSystemTimeAsFileTime(&call->Ended);
            Process(*call);
            Forget();
        }
    });
}
catch (const std::exception&)
{
}

//
// The end of a call nobody has heard of is that of a service code, see CodeDialer::EndCall.
//
void CallHistory::OnCallsChanged(const GUID& line, const OldCallUpdate *updates, UINT count, CallerSink *sink)
try
{
    if ((updates == nullptr) || (count == 0))
    {
        return;
    }
    std::vector<bool> held(count);
    for (UINT i = 0; (sink != nullptr) && (i < count); i++)
    {
        held[i] = sink->IsCallHeld(FieldOf(updates[i], 0));
    }
    Later([this, line, held, copies = std::vector<OldCallUpdate>(updates, updates + count)] {
        for (size_t i = 0; i < copies.size(); i++)
        {
            const OldCallUpdate& update = copies[i];
            const DWORD id = FieldOf(update, 0);
            const UINT64 fields = *reinterpret_cast<const UINT64 *>(update.Data + 8);
            if ((FindCall(id) == nullptr) && ((fields & CallHasDirection) == 0))
            {
                continue;
            }
            const bool isNew = FindCall(id) == nullptr;
            Call& call = AddCall(line, id);
            call.Held = isNew ? held[i] : call.Held;
            ApplyUpdate(call, update);
            if (call.Emergency && !call.EmergencyTold)
            {
                call.EmergencyTold = true;
                m_quietHours->EnterEmergencyMode();
            }
            StartLookup(call);
            Process(call);
        }
        TellWatchers(true);
        Forget();
    });
}
catch (const std::exception&)
{
}

//
// PhoneController::ReinitiateCallerLookup, for when the contacts have changed during a call
//
void CallHistory::RepeatLookup(DWORD callId)
try
{
    Later([this, callId] {
        Call *call = FindCall(callId);
        if (call != nullptr)
        {
            call->Lookup = LookupNone;
            StartLookup(*call);
            Process(*call);
        }
    });
}
catch (const std::exception&)
{
}

void CallHistory::OnTextSent(DWORD callId, PCWSTR text)
try
{
    Later([this, callId, sent = std::wstring((text != nullptr) ? text : L"")] {
        Call *call = FindCall(callId);
        if (call != nullptr)
        {
            call->Sent = sent;
            call->SentCount++;
            Process(*call);
        }
    });
}
catch (const std::exception&)
{
}

/*++

Routine Description:

    The part of PhoneController::OnCallsChanged about quiet hours. The original asked it for every
    call it did not know. Those that a line starts by itself then stayed hidden for good, so only
    incoming calls are held back here.

--*/

bool CallHistory::HoldsCall(const OldCallUpdate& update, DWORD lineCapabilities)
{
    using IsCapableFunction = BOOL(STDAPICALLTYPE *)();
    static const auto isCapable = PhoneUtilFunction<IsCapableFunction>("IsCellularVoiceCapableDevice");

    const UINT64 fields = *reinterpret_cast<const UINT64 *>(update.Data + 8);
    if (((fields & CallHasDirection) == 0) || (FieldOf(update, OffsetDirection) != DirectionIncoming))
    {
        return false;
    }
    if ((fields & (CallHasNumber | CallHasNumberText)) != 0)
    {
        const std::wstring number = ((fields & CallHasNumberText) != 0)
                                        ? TextOf(update.Data, OffsetNumberText, NumberSize)
                                        : FormatNumber(TextOf(update.Data, OffsetNumber, NumberSize));
        if (!number.empty() && m_numbers->IsEmergencyNumber(number.c_str()))
        {
            return false;
        }
    }
    if (((lineCapabilities & LineHasQuietHours) == 0) && ((isCapable == nullptr) || !isCapable()))
    {
        return false;
    }
    return m_quietHours->IsOn();
}

//
// CallInfo::UpdateCall and ApplyCallUpdateInfo
//
void CallHistory::ApplyUpdate(Call& call, const OldCallUpdate& update)
{
    const UINT64 fields = *reinterpret_cast<const UINT64 *>(update.Data + 8);

    if ((fields & CallHasConference) != 0)
    {
        call.Conference = FieldOf(update, OffsetConference);
    }
    if ((fields & CallHasActions) != 0)
    {
        call.Actions = FieldOf(update, OffsetActions);
    }
    if ((fields & CallHasVideo) != 0)
    {
        call.Video = FieldOf(update, OffsetVideo);
    }
    if ((fields & CallHasState) != 0)
    {
        call.State = FieldOf(update, OffsetState);
    }
    if ((fields & CallHasPresentation) != 0)
    {
        call.HasPresentation = true;
        call.Presentation = FieldOf(update, OffsetPresentation);
    }
    if ((fields & CallHasDirection) != 0)
    {
        call.Direction = FieldOf(update, OffsetDirection);
    }
    if ((fields & (CallHasNumber | CallHasNumberText)) != 0)
    {
        call.Number = ((fields & CallHasNumberText) != 0) ? TextOf(update.Data, OffsetNumberText, NumberSize)
                                                          : FormatNumber(TextOf(update.Data, OffsetNumber, NumberSize));
        ApplyNumber(call);
    }
    if ((fields & CallHasNetworkName) != 0)
    {
        call.NetworkName = TextOf(update.Data, OffsetNetworkName, NetworkNameSize);
        if (call.Lookup != LookupFound)
        {
            call.Name = call.NetworkName;
        }
    }
    if ((fields & CallHasReceivedText) != 0)
    {
        call.Received = TextOf(update.Data, OffsetReceivedText, ReceivedTextSize);
        call.ReceivedCount = FieldOf(update, OffsetReceivedCount);
    }
    if ((fields & CallHasType) != 0)
    {
        call.Type = FieldOf(update, OffsetType);
    }
    if ((fields & CallHasConnectTime) != 0)
    {
        CopyMemory(&call.Connected, update.Data + OffsetConnectTime, sizeof(call.Connected));
    }
    if ((fields & CallHasCause) != 0)
    {
        call.Cause = FieldOf(update, OffsetCause);
        call.CauseOperator = FindLine(call.Line).Operator.substr(0, OperatorSize - 1);
    }

    const bool before = (call.State == CallIncoming) || (call.State == CallDialing);
    if (IsZero(call.Connected) && !before && (call.State != CallIdle) && (call.State != 0))
    {
        GetSystemTimeAsFileTime(&call.Connected);
    }
    if ((call.State == CallIdle) && IsZero(call.Ended))
    {
        GetSystemTimeAsFileTime(&call.Ended);
    }
}

//
// PhoneController::_ApplyNecessaryCallFlags
//
void CallHistory::ApplyNumber(Call& call)
{
    if (call.Number.empty())
    {
        return;
    }
    if (m_numbers->IsEmergencyNumber(call.Number.c_str()))
    {
        call.Emergency = true;
    }
    if (IsNotLogged(call.Number))
    {
        call.NotLogged = true;
    }
    if (IsSameNumber(FindLine(call.Line).VoicemailNumber, call.Number))
    {
        call.Voicemail = true;
    }
}

//
// PhoneController::_BeginCallerLookup
//
void CallHistory::StartLookup(Call& call)
{
    if (m_onlyHidden && !call.Held)
    {
        return;
    }
    if (call.Name.empty() && call.Emergency)
    {
        call.Name = PhoneText(TextEmergencyNumber);
        call.Lookup = LookupFound;
        Announce(call, {call.Name});
        return;
    }
    if (call.Lookup != LookupNone)
    {
        return;
    }
    if (call.HasPresentation && (call.Presentation != PresentationAllowed))
    {
        call.Lookup = LookupFound;
        Announce(call, {call.Name});
        return;
    }
    if ((call.Presentation != PresentationAllowed) || call.Number.empty())
    {
        return;
    }

    call.Lookup = LookupRunning;
    const std::wstring number = call.Dialed.empty() ? call.Number : call.Dialed;
    const std::wstring name = (call.State != CallIncoming) ? call.Name : std::wstring();
    const HRESULT hr =
        m_lookups->AddFunction([self = Reference<CallHistory>(this), id = call.Id, number, name, held = call.Held] {
            try
            {
                ContactMatch match = {};
                const HRESULT found = FindContact(number.c_str(), name.c_str(), match);
                const bool allowed =
                    held && SUCCEEDED(found) &&
                    self.Object->m_quietHours->AllowsCall(match.Contact.IsEmpty() ? nullptr : &match.Contact,
                                                          number.c_str());
                self.Object->Later([history = self.Object, id, found, match, allowed] {
                    history->OnLookupDone(id, found, match, allowed);
                });
            }
            catch (const std::exception&)
            {
            }
        });
    if (FAILED(hr))
    {
        call.Lookup = LookupNotFound;
        FinishScreening(call, true);
    }
}

//
// CallsAssistantMode::ScreenCall. If quiet hours are off by now, the call stays as it is.
//
void CallHistory::FinishScreening(Call& call, bool allowed)
{
    if (!call.Held || !m_quietHours->IsOn())
    {
        return;
    }
    const auto sink = FindLine(call.Line).Callers;
    if (sink != nullptr)
    {
        call.Held = !allowed;
        sink->OnCallScreened(call.Id, allowed);
    }
}

//
// The line passes the contact on to the service, see CallNames.h.
//
void CallHistory::Announce(const Call& call, const CallerInfo& caller)
{
    if (m_onlyHidden)
    {
        return; // the service looks for the contact itself
    }
    const auto sink = FindLine(call.Line).Callers;
    if (sink != nullptr)
    {
        sink->OnCallerFound(call.Id, caller);
    }
}

//
// PhoneController::_SetCallerLookupInfo
//
void CallHistory::OnLookupDone(DWORD callId, HRESULT result, const ContactMatch& match, bool allowed)
{
    Call *call = FindCall(callId);
    if (call == nullptr)
    {
        return;
    }
    if (result == S_OK)
    {
        call->Contact = match.Contact;
        call->ContactPhone = match.ContactPhone;
        call->Name = match.Name.substr(0, NetworkNameSize - 1);
        call->Lookup = LookupFound;
        Announce(*call, {call->Name, match.Picture, match.RingTone});
    }
    else if (IsSameNumber(FindLine(call->Line).VoicemailNumber, call->Number))
    {
        call->Name = PhoneText(TextVoicemail);
        call->Lookup = LookupFound;
        Announce(*call, {call->Name});
    }
    else
    {
        call->Lookup = LookupNotFound;
        if (!call->Contact.IsEmpty())
        {
            //
            // Only a repeated search gets here. The original kept the name and the picture.
            //
            call->Contact = {};
            call->ContactPhone = 0;
            CallerInfo caller;
            caller.ClearRingTone = true;
            Announce(*call, caller);
        }
    }
    if (SUCCEEDED(result))
    {
        FinishScreening(*call, allowed); // the original never got here after an error
    }
    Process(*call);
    TellWatchers(false);
    Forget();
}

//
// CallHistoryItemWriter::_UpdateCallList and OnPhoneStateChanged for one call. The service kept
// a call for a while after its end. Here it is gone as soon as nothing is left to find out.
//
void CallHistory::Process(Call& call)
{
    if (m_onlyHidden && (!call.Held || (call.State != CallIdle) || (call.Lookup == LookupRunning)))
    {
        return;
    }
    if ((FindLine(call.Line).Flags & LineHasHistory) != 0)
    {
        call.HasEntry = true;
    }
    if (!call.HasEntry)
    {
        return;
    }
    UpdateEntry(call);
    if ((call.State == CallIdle) && (call.Lookup != LookupRunning))
    {
        call.Gone = true;
    }
    WriteEntry(call);
}

//
// CallHistoryItem::UpdateCallItem
//
void CallHistory::UpdateEntry(Call& call)
{
    HistoryEntry& entry = call.Entry;

    if (call.Progress == EntryNew)
    {
        if (call.NotLogged)
        {
            call.Progress = EntryIgnored;
            return;
        }
        if (call.Lookup == LookupFound)
        {
            entry.Contact = call.Contact;
            entry.ContactPhone = call.ContactPhone;
            call.LookupDone = true;
        }
        else if (call.Lookup == LookupNotFound)
        {
            entry.Contact = {};
            entry.ContactPhone = 0;
            call.LookupDone = true;
        }

        if (call.Direction == DirectionIncoming)
        {
            entry.Type = HistoryIncoming;
            call.EntryName = call.Name.empty() ? call.NetworkName : call.Name;
            entry.Name = call.EntryName.c_str();
            if (IsUsableNumber(call.Number))
            {
                call.EntryNumber = call.Number;
                entry.Number = call.EntryNumber.c_str();
            }
            call.HasNumber = true;
            entry.Flags |= HistorySeen;
            if (call.Presentation == PresentationHidden)
            {
                entry.Flags |= HistoryNumberHidden;
            }
            call.HasType = true;
        }
        else if (call.Direction == DirectionOutgoing)
        {
            entry.Type = HistoryOutgoing;
            if (!call.Dialed.empty() || !call.Number.empty())
            {
                call.EntryNumber = call.Dialed.empty() ? call.Number : call.Dialed;
                call.HasNumber = true;
            }
            if (call.HasNumber && entry.Contact.IsEmpty())
            {
                call.EntryName = call.Name;
            }
            entry.Number = call.EntryNumber.c_str();
            entry.Name = call.EntryName.c_str();
            entry.Flags |= HistorySeen;
            call.HasType = true;
        }
        if (call.Type == TypeVideo)
        {
            entry.Flags |= HistoryVideo;
        }
    }

    if (call.Type == TypeRealTimeText)
    {
        call.TextStarted = (entry.Flags & HistoryRealTimeText) == 0;
        entry.Flags |= HistoryRealTimeText;
        if (call.SentWritten != call.SentCount)
        {
            call.SentChanged = true;
            call.SentWritten = call.SentCount;
        }
        if (call.ReceivedWritten != call.ReceivedCount)
        {
            call.ReceivedChanged = true;
            call.ReceivedWritten = call.ReceivedCount;
        }
    }
    if (call.Emergency)
    {
        entry.Flags |= HistoryEmergency;
    }
    if (call.Voicemail)
    {
        entry.Flags |= HistoryVoicemail;
    }

    entry.Start = call.Connected;
    entry.Created = call.Created;
    if (call.State == CallIdle)
    {
        if (IsZero(call.Connected) && (entry.Type == HistoryIncoming))
        {
            entry.Type = HistoryMissed;
            entry.Flags &= ~HistorySeen;
            if (call.Held)
            {
                entry.Flags |= HistoryQuietHours;
            }
        }
        if (IsZero(entry.Start))
        {
            entry.Start = call.Ended;
        }
        entry.End = call.Ended;
        call.HasEnd = true;
    }
    call.HasStart = !IsZero(entry.Start);

    StringFromGUID2(call.Line, call.LineText, ARRAYSIZE(call.LineText));
    entry.Line = call.LineText;
    if ((call.Cause != 0) && !call.CauseOperator.empty() && IsCauseKnown(call.CauseOperator, call.Cause))
    {
        call.EntryOperator = call.CauseOperator;
        entry.CauseOperator = call.EntryOperator.c_str();
        entry.Cause = call.Cause;
    }
    entry.Location = L"";
    entry.Category = L"";
    entry.CategoryDescription = L"";
    call.EntryLineName = FindLine(call.Line).Name;
    entry.LineName = call.EntryLineName.c_str();
}

void CallHistory::WriteEntry(Call& call)
{
    if (m_session == nullptr)
    {
        return;
    }

    if (call.CanCreate())
    {
        HistoryContext *context = new HistoryContext(call.Id, EntryCreating);
        call.CreatedWithEnd = call.HasEnd;
        call.Progress = EntryCreating;
        if (FAILED(m_session->BeginCreateCallHistoryItem(call.Entry, m_callback, context)))
        {
            call.Progress = call.Gone ? EntryIgnored : EntryNew;
        }
        context->Release();
    }
    else if (call.CanUpdate() && FAILED(BeginUpdate(call)))
    {
        call.Progress = EntryCreated;
    }

    if ((call.SentChanged || call.ReceivedChanged) &&
        ((call.EntryId.Value[0] | call.EntryId.Value[1] | call.EntryId.Value[2]) != 0))
    {
        WriteTexts(call);
    }
}

HRESULT CallHistory::BeginUpdate(Call& call)
{
    const HistoryEntry& entry = call.Entry;
    const bool withStart = AdjustsCdmaCallTime() && !IsZero(entry.Start) && (entry.Type == HistoryOutgoing);
    const bool withCause = entry.Cause != 0;
    const int realTimeText = TRUE;

    HistoryContext *context = new HistoryContext(call.Id, EntryUpdating);
    call.Progress = EntryUpdating;
    const HRESULT hr = m_session->BeginUpdateCallDetails(
        call.EntryId, &entry.Type, withStart ? &entry.Start : nullptr, &entry.End, nullptr, entry.Location,
        withCause ? entry.CauseOperator : nullptr, withCause ? &entry.Cause : nullptr, m_callback, context,
        entry.Category, entry.CategoryDescription, &entry.Created,
        ((entry.Flags & HistoryRealTimeText) != 0) ? &realTimeText : nullptr);
    context->Release();
    return hr;
}

//
// CallHistoryItemWriter::_UpdateRTTText
//
void CallHistory::WriteTexts(Call& call)
{
    HistoryItem *item = nullptr;
    if ((call.Sent.empty() && call.Received.empty()) ||
        FAILED(m_session->GetCallItemById(call.EntryId, &item)) || (item == nullptr))
    {
        return;
    }

    IStream *stream = nullptr;
    if (call.SentChanged && SUCCEEDED(item->GetSentRTTText(AccessWrite, &stream)) && (stream != nullptr))
    {
        call.SentChanged = FAILED(WriteText(stream, call.Sent, SentTextSize));
        stream->Release();
    }
    stream = nullptr;
    if (call.ReceivedChanged && SUCCEEDED(item->GetReceivedRTTText(AccessWrite, &stream)) && (stream != nullptr))
    {
        call.ReceivedChanged = FAILED(WriteText(stream, call.Received, ReceivedTextSize));
        stream->Release();
    }
    item->Release();
}

//
// CallHistoryItemWriter::Invoke
//
void CallHistory::OnWritten(HistoryResult *result, DWORD callId, EntryState operation)
{
    Call *call = FindCall(callId);
    if ((m_session == nullptr) || (call == nullptr) || (call->Progress != operation))
    {
        return;
    }

    if (operation == EntryCreating)
    {
        HistoryId id = {};
        if (SUCCEEDED(m_session->EndCreateCallHistoryItem(result, nullptr, &id)))
        {
            call->EntryId = id;
            call->Progress = EntryCreated;
            if (call->CanUpdate() && FAILED(BeginUpdate(*call)))
            {
                call->Progress = EntryCreated;
            }
        }
        else
        {
            call->Progress = EntryNew;
        }
    }
    else if (SUCCEEDED(m_session->EndUpdateCallDetails(result)))
    {
        call->TextStarted = false;
        call->Progress = EntryDone;
    }
    else
    {
        call->Progress = EntryCreated;
    }
    Forget();
}

//
// Drops calls that are over and need nothing any more.
//
void CallHistory::Forget()
{
    const auto isDone = [this](const std::unique_ptr<Call>& call) {
        if ((call->State != CallIdle) || (call->Lookup == LookupRunning))
        {
            return false;
        }
        if (!call->HasEntry || (m_session == nullptr))
        {
            return true;
        }
        return call->Gone && (call->Progress != EntryCreating) && (call->Progress != EntryUpdating) &&
               !call->CanCreate() && !call->CanUpdate();
    };
    for (const auto& call : m_calls)
    {
        if (isDone(call))
        {
            const auto sink = FindLine(call->Line).Callers;
            if (sink != nullptr)
            {
                sink->OnCallGone(call->Id);
            }
        }
    }
    m_calls.erase(std::remove_if(m_calls.begin(), m_calls.end(), isDone), m_calls.end());
}
