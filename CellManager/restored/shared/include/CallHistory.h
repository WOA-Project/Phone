/*++

Module Name:

    CallHistory.h

Abstract:

    The call history of lines, which the phone service wrote until 23595: the classes
    CallHistoryItemWriter and CallHistoryItem, with the parts of CallInfo and CallerLookup they
    need. All of them were gone in 25346.

    The store itself is still there, with the same interfaces up to 29712, and so are the
    libraries that find a contact by its number. Only nobody writes the calls any more.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "CallNames.h"
#include "LineShim.h"
#include "QuietHours.h"
#include "WorkQueue.h"
#include <string>
#include <vector>
#include <wrl/client.h>

//
// CallHistoryClient.dll. Methods that are not used have no arguments.
//
struct HistoryId
{
    DWORD Value[3];
};

struct ContactId
{
    DWORD Value[3];

    bool IsEmpty() const
    {
        return (Value[0] | Value[1] | Value[2]) == 0;
    }
};

enum HistoryType : DWORD
{
    HistoryOutgoing = 0,
    HistoryIncoming = 1,
    HistoryMissed = 2
};

enum HistoryFlags : DWORD
{
    HistorySeen = 0x01,
    HistoryNumberHidden = 0x02,
    HistoryEmergency = 0x04,
    HistoryVoicemail = 0x08,
    HistoryQuietHours = 0x10, // did not ring
    HistoryVideo = 0x20,
    HistoryRealTimeText = 0x40
};

struct HistoryEntry // UdmCallHistoryItemCreate
{
    DWORD Type;
    DWORD Flags;
    FILETIME Start;
    FILETIME End;
    PCWSTR Line;
    PCWSTR Number;
    PCWSTR Name;
    ContactId Contact;
    DWORD ContactPhone;
    PCWSTR Location;
    PCWSTR CauseOperator;
    DWORD Cause;
    PCWSTR LineName;
    PVOID Unused1[3];
    PCWSTR Category;
    PCWSTR CategoryDescription;
    FILETIME Created;
    PVOID Unused2[2];
};
static_assert(sizeof(HistoryEntry) == 160, "HistoryEntry");
static_assert(offsetof(HistoryEntry, LineName) == 88, "HistoryEntry");
static_assert(offsetof(HistoryEntry, Created) == 136, "HistoryEntry");

struct __declspec(uuid("198c80a6-ec0e-4bc7-975d-8e9a10f2a0e0")) HistoryResult : IUnknown
{
};

struct __declspec(uuid("2871a94c-6f0d-4526-af4e-264322d77fc5")) HistoryCallback : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(HistoryResult *result, IUnknown *context) = 0;
};

struct __declspec(uuid("ecdad0f8-2540-4b24-a082-b2b68d87707e")) HistoryTask : IUnknown
{
    virtual GUID STDMETHODCALLTYPE GetTaskID() = 0;
};

struct HistoryItem : IUnknown
{
    virtual void Reserved3() = 0;
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual void Reserved6() = 0;
    virtual void Reserved7() = 0;
    virtual void Reserved8() = 0;
    virtual void Reserved9() = 0;
    virtual void Reserved10() = 0;
    virtual void Reserved11() = 0;
    virtual void Reserved12() = 0;
    virtual void Reserved13() = 0;
    virtual void Reserved14() = 0;
    virtual void Reserved15() = 0;
    virtual void Reserved16() = 0;
    virtual void Reserved17() = 0;
    virtual void Reserved18() = 0;
    virtual void Reserved19() = 0;
    virtual void Reserved20() = 0;
    virtual void Reserved21() = 0;
    virtual void Reserved22() = 0;
    virtual void Reserved23() = 0;
    virtual void Reserved24() = 0;
    virtual void Reserved25() = 0;
    virtual void Reserved26() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSentRTTText(int access, IStream **stream) = 0;     // 27
    virtual HRESULT STDMETHODCALLTYPE GetReceivedRTTText(int access, IStream **stream) = 0; // 28
};

struct HistorySession : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetCallItemById(const HistoryId& id, HistoryItem **item) = 0; // 3
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual void Reserved6() = 0;
    virtual void Reserved7() = 0;
    virtual void Reserved8() = 0;
    virtual void Reserved9() = 0;
    virtual HRESULT STDMETHODCALLTYPE BeginCreateCallHistoryItem(const HistoryEntry& entry, HistoryCallback *callback,
                                                                 IUnknown *context) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE EndCreateCallHistoryItem(HistoryResult *result, HistoryItem **item,
                                                               HistoryId *id) = 0; // 11
    virtual void Reserved12() = 0;
    virtual void Reserved13() = 0;
    virtual void Reserved14() = 0;
    virtual void Reserved15() = 0;
    virtual HRESULT STDMETHODCALLTYPE BeginUpdateCallDetails(const HistoryId& id, const DWORD *type,
                                                             const FILETIME *start, const FILETIME *end,
                                                             const int *seen, PCWSTR location, PCWSTR causeOperator,
                                                             const DWORD *cause, HistoryCallback *callback,
                                                             IUnknown *context, PCWSTR category,
                                                             PCWSTR categoryDescription, const FILETIME *created,
                                                             const int *realTimeText) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE EndUpdateCallDetails(HistoryResult *result) = 0;     // 17
};

struct HistoryDataSession : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetCallHistorySession(PCWSTR account, HistorySession **session) = 0; // 3
    virtual void Reserved4() = 0;
    virtual void Reserved5() = 0;
    virtual HRESULT STDMETHODCALLTYPE DisconnectSession() = 0; // 6
};

//
// HistoryStore.cpp. The store tells when it is ready for a user, now or later.
//
using HistoryReadyCallback = void (*)(void *context, UINT64 user);

HRESULT WatchHistoryStore(HistoryReadyCallback callback, void *context, void **watch);
void UnwatchHistoryStore(void *watch); // waits for the callback
HRESULT OpenHistoryStore(UINT64 user, HistoryDataSession **store);
void CancelHistoryTask(const GUID& task);

//
// ContactLookup.cpp: CallerLookup, PoomContactWorkItem and FindContact. This waits.
//
struct ContactMatch
{
    ContactId Contact;
    DWORD ContactPhone; // which of its numbers
    std::wstring Name;
    std::wstring Picture;
    std::wstring RingTone;
};

HRESULT FindContact(PCWSTR number, PCWSTR name, ContactMatch& match); // S_FALSE: none. Error: not possible to ask

//
// A copy of what is known about a call, for those who have to look at all of them
//
struct KnownCall
{
    DWORD Id;
    DWORD Conference; // 0: in none
    GUID Line;
    DWORD State;
    DWORD Direction;
    FILETIME Connected;
    std::wstring Name;
    std::wstring Number;
    DWORD Actions; // that the network allows, see CallVerb
    DWORD Type;    // 2: a text call
    DWORD Video;   // 2: the own camera is only shown because the call has video
};

struct CallWatcher : IUnknown
{
    virtual void STDMETHODCALLTYPE OnCalls(const std::vector<KnownCall>& calls,
                                           bool changed) = 0; // false: only a name was found
};

//
// One for the lines of a factory. No method waits, all work is done in order on m_queue, and
// only there the fields are used.
//
class CallHistory : public Object<IUnknown>, public CallScreener
{
    class Callback;

    struct Line
    {
        GUID Id;
        DWORD Flags;
        std::wstring Name;
        std::wstring Operator;
        std::wstring VoicemailNumber;
        Microsoft::WRL::ComPtr<CallerSink> Callers;
    };

    enum LookupState
    {
        LookupNone,
        LookupRunning,
        LookupFound,
        LookupNotFound
    };

    enum EntryState
    {
        EntryNew,
        EntryCreating,
        EntryCreated,
        EntryUpdating,
        EntryDone,
        EntryIgnored
    };

    struct Call
    {
        //
        // CallInfo
        //
        DWORD Id = 0;
        DWORD Conference = 0;
        GUID Line = {};
        DWORD State = 0;
        DWORD Direction = 0;
        DWORD Presentation = 0;
        bool HasPresentation = false;
        DWORD Type = 0;
        DWORD Actions = 0;
        DWORD Video = 0;
        DWORD Cause = 0;
        std::wstring CauseOperator;
        std::wstring Number;
        std::wstring Dialed;
        std::wstring NetworkName;
        std::wstring Name;
        LookupState Lookup = LookupNone;
        ContactId Contact = {};
        DWORD ContactPhone = 0;
        bool Emergency = false;
        bool Voicemail = false;
        bool NotLogged = false;
        bool Held = false; // by quiet hours, see CallNames
        bool EmergencyTold = false;
        FILETIME Created = {};
        FILETIME Connected = {};
        FILETIME Ended = {};
        DWORD ReceivedCount = 0;
        DWORD SentCount = 0;
        std::wstring Received;
        std::wstring Sent;

        //
        // CallHistoryItem
        //
        bool HasEntry = false;
        EntryState Progress = EntryNew;
        HistoryEntry Entry = {};
        HistoryId EntryId = {};
        WCHAR LineText[39] = {};
        std::wstring EntryNumber;
        std::wstring EntryName;
        std::wstring EntryOperator;
        std::wstring EntryLineName;
        bool LookupDone = false;
        bool HasType = false;
        bool HasNumber = false;
        bool HasEnd = false;
        bool CreatedWithEnd = false;
        bool HasStart = false;
        bool Gone = false;
        bool TextStarted = false;
        DWORD ReceivedWritten = 0;
        DWORD SentWritten = 0;
        bool ReceivedChanged = false;
        bool SentChanged = false;

        bool CanCreate() const
        {
            return (Progress == EntryNew) && ((LookupDone && HasType && HasNumber && HasStart) || Gone);
        }
        bool CanUpdate() const
        {
            return (Progress == EntryCreated) && ((HasEnd && !CreatedWithEnd) || TextStarted);
        }
    };

    WorkQueue *const m_queue;
    WorkQueue *const m_lookups;
    SpecialNumberList *const m_numbers;
    QuietHours *const m_quietHours;
    const bool m_onlyHidden; // the service has its own history, and only misses what quiet hours hide from it
    Callback *m_callback;
    void *m_watch = nullptr;
    HistoryDataSession *m_store = nullptr;
    HistorySession *m_session = nullptr;
    std::vector<Line> m_lines;
    std::vector<std::unique_ptr<Call>> m_calls;
    std::vector<Microsoft::WRL::ComPtr<CallWatcher>> m_watchers;
    bool m_stopped = false;

    ~CallHistory();

    template <class Function>
    void Later(Function&& function);

    Line& FindLine(const GUID& id);
    Call *FindCall(DWORD id);
    Call& AddCall(const GUID& line, DWORD id);

    void Open(UINT64 user);
    void Close();
    void ApplyUpdate(Call& call, const OldCallUpdate& update);
    void ApplyNumber(Call& call);
    void StartLookup(Call& call);
    void Announce(const Call& call, const CallerInfo& caller);
    void OnLookupDone(DWORD callId, HRESULT result, const ContactMatch& match, bool allowed);
    void FinishScreening(Call& call, bool allowed);
    void UpdateEntry(Call& call);
    void WriteEntry(Call& call);
    void WriteTexts(Call& call);
    HRESULT BeginUpdate(Call& call);
    void OnWritten(HistoryResult *result, DWORD callId, EntryState operation);
    void Process(Call& call);
    void Forget();
    void TellWatchers(bool changed);

    static void OnStoreReady(void *context, UINT64 user);

public:
    explicit CallHistory(SpecialNumberList *numbers, bool onlyHidden = false);
    HRESULT Start();
    void Shutdown();

    void OnLineState(const GUID& line, DWORD flags);
    void OnLineConfiguration(const GUID& line, const OldLineConfig& config);
    void OnLineOperator(const GUID& line, PCWSTR number);
    void OnLineGone(const GUID& line);
    void AddWatcher(CallWatcher *watcher);
    void SetCallerSink(const GUID& line, CallerSink *sink);
    void OnDial(const GUID& line, DWORD callId, PCWSTR number);
    void OnDialFailed(DWORD callId);
    void OnCallsChanged(const GUID& line, const OldCallUpdate *updates, UINT count, CallerSink *sink = nullptr);
    void OnTextSent(DWORD callId, PCWSTR text);
    void RepeatLookup(DWORD callId);
    bool HoldsCall(const OldCallUpdate& update, DWORD lineCapabilities) override;
};
