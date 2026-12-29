/*++

Module Name:

    WindowsPhone.cpp

Abstract:

    The phone, through the public functions of Windows: lines, calls, history, contacts.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "WindowsPhone.h"
#include "DialMedia.h"
#include "LineInventory.h"

namespace CallsApp
{
template <typename F>
static auto
Try(F get,
    decltype(get()) otherwise) -> decltype(get())
{
    try
    {
        return get();
    }
    catch (Platform::Exception ^)
    {
        return otherwise;
    }
}

static std::wstring
Safe(String ^text)
{
    return text ? Std(text) : std::wstring();
}

/*++

Routine Description:

    Why there is no line can only be seen on the phone. LocalState\lines.txt has the steps of
    the last start and their results, no names and no numbers.

--*/

static void
NoteStep(wchar_t const *step,
         HRESULT result = S_OK,
         std::wstring const &more = {})
{
    static bool fresh = true;
    static SRWLOCK lock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&lock);
    auto path = Std(Windows::Storage::ApplicationData::Current->LocalFolder->Path) + L"\\lines.txt";
    CREATEFILE2_EXTENDED_PARAMETERS options = {sizeof(options), FILE_ATTRIBUTE_NORMAL};
    auto file = CreateFile2(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                            fresh ? CREATE_ALWAYS : OPEN_ALWAYS, &options);
    fresh = false;
    if (file != INVALID_HANDLE_VALUE)
    {
        SYSTEMTIME now;
        wchar_t text[400];
        GetLocalTime(&now);
        auto length = swprintf_s(text, L"%02u:%02u:%02u.%03u %s %08lX %.300s\r\n", now.wHour,
                                 now.wMinute, now.wSecond, now.wMilliseconds, step,
                                 static_cast<unsigned long>(result), more.c_str());
        DWORD written;
        if (length > 0)
        {
            WriteFile(file, text, length * sizeof(wchar_t), &written, nullptr);
        }
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&lock);
}

/*++

Routine Description:

    Whether a line is the one of a SIM. PhoneOm.dll of current builds no longer knows that type and
    PhoneLine::Transport says VoipApp for it. The phone service still tells: PhoneGetLinesEx gives
    the lines with a capability that only cellular lines have. Windows asked the same way.

--*/

static bool
IsSimLine(HMODULE phoneOm,
          GUID const &id,
          bool &classified)
{
    classified = false;
    const DWORD cellularLines = 0x80;
    auto initialize = phoneOm ? reinterpret_cast<HRESULT(STDAPICALLTYPE *)()>(
                                    GetProcAddress(phoneOm, "PhoneAPIInitialize"))
                              : nullptr;
    auto uninitialize = phoneOm ? reinterpret_cast<HRESULT(STDAPICALLTYPE *)()>(
                                      GetProcAddress(phoneOm, "PhoneAPIUninitialize"))
                                : nullptr;
    auto getLines = phoneOm ? reinterpret_cast<HRESULT(STDAPICALLTYPE *)(DWORD, GUID **, UINT *)>(
                                  GetProcAddress(phoneOm, "PhoneGetLinesEx"))
                            : nullptr;
    if (!initialize || !uninitialize || !getLines || FAILED(initialize()))
    {
        return false;
    }
    GUID *lines = nullptr;
    UINT count = 0;
    classified = SUCCEEDED(getLines(cellularLines, &lines, &count)) && (!count || lines);
    bool found = classified && lines && std::find(lines, lines + count, id) != lines + count;
    LocalFree(lines);
    uninitialize();
    return found;
}

static Line
ReadLine(PhoneLine ^from,
         bool cellular)
{
    Line line;
    line.id = from->Id;
    line.name = Safe(Try([&] { return from->DisplayName; }, nullptr));
    line.network = Safe(Try([&] { return from->NetworkName; }, nullptr));
    line.cellular = cellular;
    line.canDial = Try([&] { return from->CanDial; }, false);
    line.color = Try([&] { return from->DisplayColor; }, Windows::UI::Color{});
    if (auto details = Try([&] { return from->CellularDetails; }, nullptr))
    {
        line.slot = Try([&] { return details->SimSlotIndex; }, -1);
        auto text = Safe(Try(
            [&]
            {
                return details->GetNetworkOperatorDisplayText(
                    PhoneLineNetworkOperatorDisplayTextLocation::Dialer);
            },
            nullptr));
        if (!text.empty())
        {
            line.network = text;
        }
    }
    if (auto voicemail = Try([&] { return from->Voicemail; }, nullptr))
    {
        line.voicemailNumber = Safe(Try([&] { return voicemail->Number; }, nullptr));
        line.voicemailCount = Try([&] { return voicemail->MessageCount; }, 0);
    }
    line.video = Try(
        [&]
        {
            return from->VideoCallingCapabilities &&
                   from->VideoCallingCapabilities->IsVideoCallingCapable;
        },
        false);
    if (auto configuration = Try([&] { return from->LineConfiguration; }, nullptr))
    {
        if (auto properties = Try([&] { return configuration->ExtendedProperties; }, nullptr))
        {
            auto flag = [&](String ^name)
            {
                return Try(
                    [&]
                    {
                        auto value = dynamic_cast<Platform::IBox<bool> ^>(
                            properties->HasKey(name) ? properties->Lookup(name) : nullptr);
                        return value && value->Value;
                    },
                    false);
            };

            line.muteKeys = flag(L"ShouldMuteKeypadDtmfTones");

            //
            // CallsPresenters checks for the phone contract before looking
            // up these two flags on the outgoing line.
            //
            if (Try(
                    []
                    {
                        return WF::Metadata::ApiInformation::IsTypePresent(
                            L"Windows.ApplicationModel.Calls.CallsPhoneContract");
                    },
                    false))
            {
                line.rtt = flag(L"IsRealTimeTextCallingEnabled");
                line.rttAutomatic = flag(L"IsRealTimeTextCallingAutomaticEnabled");
            }
        }
    }
    return line;
}

Call
ReadCall(PhoneCallHistoryEntry ^from)
{
    Call call;
    call.id = Safe(from->Id);
    if (auto address = from->Address)
    {
        call.number = Safe(address->RawAddress);
        call.name = Safe(address->DisplayName);
        call.contactId = Safe(address->ContactId);
    }
    call.kind = from->IsSuppressed ? CallKind::Suppressed
                : from->IsMissed   ? CallKind::Missed
                : from->IsIncoming ? CallKind::Answered
                                   : CallKind::Outgoing;
    call.start = from->StartTime.UniversalTime;
    call.duration = from->Duration ? from->Duration->Value.Duration : 0;
    if (from->IsMissed)
    {
        call.ringing = call.duration;
        call.duration = 0;
    }
    call.video = from->Media == PhoneCallHistoryEntryMedia::Video;
    call.withheld = from->IsCallerIdBlocked;
    call.emergency = from->IsEmergency;
    call.voicemail = from->IsVoicemail;
    call.seen = from->IsSeen;
    if (from->SourceIdKind == PhoneCallHistorySourceIdKind::CellularPhoneLineId)
    {
        IIDFromString(from->SourceId->Data(), &call.line);
    }
    else
    {
        call.application = true;
        call.app = Safe(from->SourceDisplayName);
    }
    return call;
}

static wchar_t const *
KindText(ContactPhoneKind kind)
{
    switch (kind)
    {
    case ContactPhoneKind::Home:
        return L"IDS_PHONEKIND_HOME";
    case ContactPhoneKind::Mobile:
        return L"IDS_PHONEKIND_MOBILE";
    case ContactPhoneKind::Work:
        return L"IDS_PHONEKIND_WORK";
    case ContactPhoneKind::Pager:
        return L"IDS_PHONEKIND_PAGER";
    case ContactPhoneKind::BusinessFax:
        return L"IDS_PHONEKIND_BUSINESSFAX";
    case ContactPhoneKind::HomeFax:
        return L"IDS_PHONEKIND_HOMEFAX";
    case ContactPhoneKind::Company:
        return L"IDS_PHONEKIND_COMPANY";
    case ContactPhoneKind::Assistant:
        return L"IDS_PHONEKIND_ASSISTANT";
    case ContactPhoneKind::Radio:
        return L"IDS_PHONEKIND_RADIO";
    default:
        return L"IDS_PHONEKIND_OTHER";
    }
}

struct WindowsPhone : IPhone, std::enable_shared_from_this<WindowsPhone>
{
    std::function<void()> m_changed;
    Windows::UI::Core::CoreDispatcher ^m_dispatcher;
    PhoneCallStore ^m_store;
    PhoneLineWatcher ^m_watcher;
    PhoneCallHistoryStore ^m_history;
    ContactStore ^m_contacts;
    std::map<GUID, PhoneLine ^, GuidLess> m_phoneLines;
    std::set<GUID, GuidLess> m_simLines;
    LineInventory m_inventory;
    HMODULE m_phoneOm = nullptr; // the one of the package

    HMODULE
    PhoneOm()
    {
        if (!m_phoneOm)
        {
            m_phoneOm = LoadPackagedLibrary(L"PhoneOm.dll", 0);
        }
        return m_phoneOm;
    }
    std::map<std::wstring, PhoneCallHistoryEntry ^> m_entries;
    std::vector<Line> m_lines;
    std::vector<Call> m_calls;
    std::vector<Person> m_people;
    WUX::DispatcherTimer ^m_timer;
    bool m_reading = false, m_again = false;

    void
    OnWindow(std::function<void()> action)
    {
        m_dispatcher->RunAsync(
            Windows::UI::Core::CoreDispatcherPriority::Normal,
            ref new Windows::UI::Core::DispatchedHandler([action] { action(); }));
    }

    void
    OnLineEvent(std::function<void()> action)
    {
        m_inventory.Queued();
        OnWindow(
            [this, action]
            {
                m_inventory.Dispatched();
                action();
            });
    }

    //
    // Windows has no public event for new history entries, so the call state is watched and the
    // list read again soon after.
    //
    void
    ReadSoon()
    {
        m_timer->Stop();
        m_timer->Start();
    }

    task<void>
    Start(std::function<void()> changed) override
    {
        m_changed = std::move(changed);
        m_dispatcher = Windows::UI::Core::CoreWindow::GetForCurrentThread()->Dispatcher;
        m_timer = ref new WUX::DispatcherTimer();
        m_timer->Interval = WF::TimeSpan{10000000};
        m_timer->Tick += ref new WF::EventHandler<Object ^>(
            [this](Object ^, Object ^)
            {
                m_timer->Stop();
                ReadPeople().then([this] { return ReadHistory(); }, Here());
            });
        PhoneCallManager::CallStateChanged += ref new WF::EventHandler<Object ^>(
            [this](Object ^, Object ^) { OnWindow([this] { ReadSoon(); }); });
        WUX::Window::Current->Activated += ref new WUX::WindowActivatedEventHandler(
            [this](Object ^, Windows::UI::Core::WindowActivatedEventArgs ^args)
            {
                if (args->WindowActivationState !=
                        Windows::UI::Core::CoreWindowActivationState::Deactivated &&
                    m_history)
                {
                    ReadSoon();
                }
            });
        return OpenLines()
            .then([this] { return OpenPeople(); }, Here())
            .then([this] { return OpenHistory(); }, Here());
    }

    static concurrency::task_continuation_context
    Here()
    {
        return concurrency::task_continuation_context::use_current();
    }

    task<void>
    OpenLines()
    {
        return create_task(PhoneCallManager::RequestStoreAsync())
            .then(
                [this](task<PhoneCallStore ^> opened) -> task<void>
                {
                    concurrency::task_completion_event<void> done;
                    try
                    {
                        m_store = opened.get();
                        NoteStep(L"RequestStoreAsync", m_store ? S_OK : E_ACCESSDENIED);
                        if (!m_store)
                        {
                            return concurrency::task_from_result();
                        }
                        m_watcher = m_store->RequestLineWatcher();
                        auto read = [this](Platform::Guid id)
                        { OnLineEvent([this, id] { AddLine(id, true); }); };
                        m_watcher->LineAdded +=
                            ref new WF::TypedEventHandler<PhoneLineWatcher ^,
                                                          PhoneLineWatcherEventArgs ^>(
                                [read](PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^args)
                                { read(args->LineId); });
                        m_watcher->LineUpdated +=
                            ref new WF::TypedEventHandler<PhoneLineWatcher ^,
                                                          PhoneLineWatcherEventArgs ^>(
                                [read](PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^args)
                                { read(args->LineId); });
                        m_watcher->LineRemoved +=
                            ref new WF::TypedEventHandler<PhoneLineWatcher ^,
                                                          PhoneLineWatcherEventArgs ^>(
                                [this](PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^args)
                                {
                                    GUID id = args->LineId;
                                    OnLineEvent(
                                        [this, id]
                                        {
                                            m_inventory.Remove(id);
                                            m_phoneLines.erase(id);
                                            m_simLines.erase(id);
                                            ReadLines();
                                        });
                                });
                        m_watcher->EnumerationCompleted +=
                            ref new WF::TypedEventHandler<PhoneLineWatcher ^, Object ^>(
                                [this, done](PhoneLineWatcher ^, Object ^)
                                {
                                    NoteStep(L"EnumerationCompleted");
                                    OnLineEvent(
                                        [this, done]
                                        {
                                            m_inventory.EnumerationCompleted();
                                            done.set();
                                            m_changed();
                                        });
                                });
                        m_watcher->Stopped +=
                            ref new WF::TypedEventHandler<PhoneLineWatcher ^, Object ^>(
                                [this](PhoneLineWatcher ^, Object ^)
                                {
                                    OnLineEvent([this] { m_inventory.Stopped(); });
                                    NoteStep(L"watcher stopped");
                                });
                        m_watcher->Start();
                    }
                    catch (Platform::Exception ^error)
                    {
                        NoteStep(L"RequestStoreAsync or watcher", error->HResult);
                        return concurrency::task_from_result();
                    }
                    //
                    // Not every phone service says when it is done.
                    //
                    create_task(
                        [done]
                        {
                            Sleep(3000);
                            done.set();
                        });
                    return create_task(done);
                },
                Here())
            .then([this] { return AskDefaultLine(); }, Here());
    }

    //
    // The watcher gives up on all lines if Windows can not read one of them.
    //
    task<void>
    AskDefaultLine()
    {
        if (!m_store || !m_phoneLines.empty())
        {
            return concurrency::task_from_result();
        }
        try
        {
            return create_task(m_store->GetDefaultLineAsync())
                .then(
                    [this](task<Platform::Guid> asked) -> task<void>
                    {
                        try
                        {
                            auto id = asked.get();
                            NoteStep(L"no line from the watcher, GetDefaultLineAsync", S_OK,
                                     Std(id.ToString()));
                            if (!IsEmpty(id) && m_phoneLines.empty())
                            {
                                return AddLine(id, false);
                            }
                        }
                        catch (Platform::Exception ^error)
                        {
                            NoteStep(L"no line from the watcher, GetDefaultLineAsync",
                                     error->HResult);
                        }
                        return concurrency::task_from_result();
                    },
                    Here());
        }
        catch (Platform::Exception ^error)
        {
            NoteStep(L"GetDefaultLineAsync", error->HResult);
            return concurrency::task_from_result();
        }
    }

    task<void>
    AddLine(Platform::Guid id,
            bool fromWatcher)
    {
        GUID key = id;
        auto ticket = m_inventory.Begin(key, fromWatcher);
        if (!ticket)
        {
            return concurrency::task_from_result();
        }

        auto name = Std(id.ToString());
        auto operation = Try([&] { return PhoneLine::FromIdAsync(id); }, nullptr);
        if (!operation)
        {
            m_inventory.Failed(key, ticket);
            return concurrency::task_from_result();
        }

        return create_task(operation)
            .then(
                [this, name, key, ticket](task<PhoneLine ^> found)
                {
                    try
                    {
                        auto line = found.get();
                        if (!m_inventory.Current(key, ticket))
                        {
                            return;
                        }

                        if (!line)
                        {
                            m_inventory.Failed(key, ticket);
                            NoteStep(L"FromIdAsync gave nothing", E_POINTER, name);
                            return;
                        }
                        GUID received = line->Id;
                        if (!IsEqualGUID(key, received))
                        {
                            m_inventory.Failed(key, ticket);
                            return;
                        }

                        bool classified = true;
                        bool cellular =
                            Try([&] { return line->Transport == PhoneLineTransport::Cellular; },
                                false) ||
                            IsSimLine(PhoneOm(), key, classified);
                        if (cellular)
                        {
                            m_simLines.insert(key);
                        }
                        else if (classified)
                        {
                            m_simLines.erase(key);
                        }

                        NoteStep(
                            L"line", S_OK,
                            name + L" transport " +
                                std::to_wstring(
                                    Try([&] { return static_cast<int>(line->Transport); }, -1)) +
                                L" SIM " + (cellular ? L"1" : L"0") +
                                L" CanDial " +
                                std::to_wstring(Try([&] { return line->CanDial ? 1 : 0; }, -1)) +
                                L" network state " +
                                std::to_wstring(
                                    Try([&] { return static_cast<int>(line->NetworkState); }, -1)));
                        if (!m_phoneLines.count(key))
                        {
                            line->LineChanged +=
                                ref new WF::TypedEventHandler<PhoneLine ^, Object ^>(
                                    [this](PhoneLine ^, Object ^)
                                    { OnLineEvent([this] { ReadLines(); }); });
                        }
                        m_phoneLines[key] = line;
                        m_inventory.Finish(key, ticket, classified);
                        ReadLines();
                    }
                    catch (Platform::Exception ^error)
                    {
                        m_inventory.Failed(key, ticket);
                        NoteStep(L"FromIdAsync", error->HResult, name);
                    }
                },
                Here());
    }

    void
    ReadLines()
    {
        m_lines.clear();
        for (auto &line : m_phoneLines)
        {
            m_lines.push_back(ReadLine(line.second, m_simLines.count(line.first) != 0));
        }
        std::stable_sort(m_lines.begin(), m_lines.end(), [](Line const &a, Line const &b)
                         { return a.cellular != b.cellular ? a.cellular : a.slot < b.slot; });
        RefreshVoicemail();
        m_changed();
    }

    task<void>
    OpenPeople()
    {
        return create_task(
                   ContactManager::RequestStoreAsync(ContactStoreAccessType::AllContactsReadOnly))
            .then(
                [this](task<ContactStore ^> opened) -> task<void>
                {
                    try
                    {
                        m_contacts = opened.get();
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                    if (!m_contacts)
                    {
                        return concurrency::task_from_result(); // the user said no
                    }
                    m_contacts->ContactChanged +=
                        ref new WF::TypedEventHandler<ContactStore ^, ContactChangedEventArgs ^>(
                            [this](ContactStore ^, ContactChangedEventArgs ^)
                            { OnWindow([this] { ReadSoon(); }); });
                    return ReadPeople();
                },
                Here());
    }

    task<void>
    ReadPeople()
    {
        if (!m_contacts)
        {
            return concurrency::task_from_result();
        }
        return create_task(m_contacts->FindContactsAsync())
            .then(
                [this](task<WFC::IVectorView<Contact ^> ^> found)
                {
                    try
                    {
                        auto list = found.get();
                        m_people.clear();
                        for (auto contact : list)
                        {
                            if (!contact->Phones->Size)
                            {
                                continue;
                            }
                            Person person{
                                Safe(contact->Id), Safe(contact->DisplayName), {}, contact};
                            for (auto phone : contact->Phones)
                            {
                                person.numbers.push_back(
                                    {Safe(phone->Number), Std(Text(KindText(phone->Kind)))});
                            }
                            m_people.push_back(person);
                        }
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                },
                Here());
    }

    task<void>
    OpenHistory()
    {
        return create_task(PhoneCallHistoryManager::RequestStoreAsync(
                               PhoneCallHistoryStoreAccessType::AllEntriesReadWrite))
            .then(
                [this](task<PhoneCallHistoryStore ^> opened) -> task<void>
                {
                    try
                    {
                        m_history = opened.get();
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                    return m_history ? ReadHistory() : concurrency::task_from_result();
                },
                Here());
    }

    task<void>
    ReadBatches(PhoneCallHistoryEntryReader ^reader,
                std::shared_ptr<std::vector<PhoneCallHistoryEntry ^>> all)
    {
        return create_task(reader->ReadBatchAsync())
            .then(
                [this, reader, all](WFC::IVectorView<PhoneCallHistoryEntry ^> ^batch) -> task<void>
                {
                    if (!batch->Size || all->size() > 3000)
                    {
                        return concurrency::task_from_result();
                    }
                    for (auto entry : batch)
                    {
                        all->push_back(entry);
                    }
                    return ReadBatches(reader, all);
                },
                Here());
    }

    task<void>
    ReadHistory()
    {
        if (!m_history)
        {
            return concurrency::task_from_result();
        }
        if (m_reading)
        {
            m_again = true;
            return concurrency::task_from_result();
        }
        m_reading = true;
        auto all = std::make_shared<std::vector<PhoneCallHistoryEntry ^>>();
        return ReadBatches(m_history->GetEntryReader(), all)
            .then(
                [this, all](task<void> read)
                {
                    m_reading = false;
                    try
                    {
                        read.get();
                        m_entries.clear();
                        m_calls.clear();
                        std::map<std::wstring, std::pair<Person const *, Number const *>>
                            known; // by the last seven digits
                        auto key = [](std::wstring const &number)
                        {
                            auto digits = OnlyDigits(number);
                            return digits.size() > 7 ? digits.substr(digits.size() - 7) : digits;
                        };
                        for (auto &person : m_people)
                        {
                            for (auto &number : person.numbers)
                            {
                                known.insert({key(number.number), {&person, &number}});
                            }
                        }
                        for (auto entry : *all)
                        {
                            auto call = ReadCall(entry);
                            auto found = known.find(key(call.number));
                            if (call.app.empty() && !call.number.empty() && found != known.end() &&
                                SameNumber(found->second.second->number, call.number))
                            {
                                call.name = found->second.first->name;
                                call.contactId = found->second.first->id;
                                call.numberKind = found->second.second->kind;
                            }
                            m_entries[call.id] = entry;
                            m_calls.push_back(call);
                        }
                        std::stable_sort(m_calls.begin(), m_calls.end(),
                                         [](Call const &a, Call const &b)
                                         { return a.start > b.start; });
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                    m_changed();
                    if (m_again)
                    {
                        m_again = false;
                        ReadSoon();
                    }
                },
                Here());
    }

    std::vector<Line>
    Lines() override
    {
        return m_lines;
    }

    bool
    HasStableLineSnapshot() const override
    {
        return m_inventory.Stable(m_lines);
    }

    std::vector<Call>
    Calls() override
    {
        return m_calls;
    }

    std::vector<Person>
    People() override
    {
        return m_people;
    }

    ContactStore ^
    PickerContactStore() override
    {
        return m_contacts;
    }

    //
    // The messages come from PhoneVoicemail.dll of the driver package. Without it, or without
    // CellularLineAdapter, the app only counts and calls.
    //
    std::unique_ptr<VoicemailStore> m_voicemail;
    std::set<GUID, GuidLess> m_noted;

    void
    RefreshVoicemail()
    {
        if (!m_voicemail)
        {
            auto phoneOm = PhoneOm();
            if (!phoneOm)
            {
                return;
            }
            m_voicemail = std::make_unique<VoicemailStore>(phoneOm,
                                                           [this]
                                                           {
                                                               OnWindow(
                                                                   [this]
                                                                   {
                                                                       NoteVoicemail();
                                                                       m_changed();
                                                                   });
                                                           });
        }
        std::vector<GUID> lines;
        for (auto &line : m_lines)
        {
            if (line.cellular)
            {
                lines.push_back(line.id);
            }
        }
        m_voicemail->Refresh(lines);
    }

    void
    NoteVoicemail()
    {
        for (auto &line : m_lines)
        {
            if (!line.cellular || !m_noted.insert(line.id).second)
            {
                continue;
            }
            auto state = m_voicemail->StateOf(line.id);
            NoteStep(L"voicemail", state.result,
                     L"provisioning " + std::to_wstring(state.provisioning) + L" connection " +
                         std::to_wstring(state.connection) + L" messages " +
                         std::to_wstring(state.messages.size()));
        }
    }

    VoicemailState
    VoicemailOf(GUID const &line)
    {
        return m_voicemail ? m_voicemail->StateOf(line) : VoicemailState();
    }

    std::vector<Voicemail>
    Voicemails(GUID const &line) override
    {
        std::vector<Voicemail> all;
        for (auto &from : VoicemailOf(line).messages)
        {
            Voicemail message;
            message.id = from.id;
            message.number = from.number;
            message.time = static_cast<long long>(from.time);
            message.duration = from.seconds * 10000000ll;
            message.heard = from.heard;
            for (auto &person : m_people)
            {
                auto number = std::find_if(
                    person.numbers.begin(), person.numbers.end(), [&](Number const &one)
                    { return !from.number.empty() && SameNumber(one.number, from.number); });
                if (number == person.numbers.end())
                {
                    continue;
                }
                message.name = person.name;
                message.contactId = person.id;
                message.numberKind = number->kind;
                break;
            }
            all.push_back(message);
        }
        return all;
    }

    bool
    HasVisualVoicemail(GUID const &line) override
    {
        auto state = VoicemailOf(line);
        return state.HasMessages() || state.NeedsPassword() || state.wizard;
    }

    int
    VoicemailConnection(GUID const &line) override
    {
        return static_cast<int>(VoicemailOf(line).connection);
    }

    bool
    NeedsVoicemailPassword(GUID const &line) override
    {
        return VoicemailOf(line).NeedsPassword();
    }

    bool
    VoicemailNeedsDataSim(GUID const &line) override
    {
        return VoicemailOf(line).provisioning == 9;
    }

    bool
    NeedsVoicemailWizard(GUID const &line) override
    {
        return VoicemailOf(line).wizard;
    }

    void
    DeleteVoicemail(GUID const &line,
                    std::wstring const &id) override
    {
        if (m_voicemail)
        {
            m_voicemail->Delete(line, id);
        }
    }

    void
    SetHeard(GUID const &line,
             std::wstring const &id) override
    {
        if (m_voicemail)
        {
            m_voicemail->SetHeard(line, id);
        }
    }

    void
    SyncVoicemail(GUID const &line) override
    {
        if (m_voicemail)
        {
            m_voicemail->Sync(line);
        }
    }

    //
    // It is only sent. If it is wrong the line asks for one again.
    //
    bool
    SaveVoicemailPassword(GUID const &line,
                          std::wstring const &password) override
    {
        if (m_voicemail)
        {
            m_voicemail->SavePassword(line, password);
        }
        return m_voicemail != nullptr;
    }

    void
    FetchVoicemail(GUID const &line,
                   std::wstring const &id,
                   std::function<void(std::wstring)> ready) override
    {
        if (!m_voicemail)
        {
            ready(L"");
            return;
        }
        m_voicemail->Fetch(line, id,
                           [this, ready](HRESULT hr, std::wstring file)
                           {
                               if (FAILED(hr))
                               {
                                   NoteStep(L"voicemail audio", hr);
                               }
                               OnWindow([ready, file] { ready(file); });
                           });
    }

    bool
    Dial(GUID const &id,
         std::wstring const &number,
         std::wstring const &name,
         bool video,
         bool rtt) override
    {
        static_assert(static_cast<int>(PhoneCallMedia::Audio) == static_cast<int>(DialMedia::Audio),
                      "PhoneCallMedia::Audio");
        static_assert(static_cast<int>(PhoneCallMedia::AudioAndVideo) ==
                          static_cast<int>(DialMedia::AudioAndVideo),
                      "PhoneCallMedia::AudioAndVideo");
        static_assert(static_cast<int>(PhoneCallMedia::AudioAndRealTimeText) ==
                          static_cast<int>(DialMedia::AudioAndRealTimeText),
                      "PhoneCallMedia::AudioAndRealTimeText");

        auto line = m_phoneLines.find(id);
        if (line != m_phoneLines.end())
        {
            try
            {
                auto options = ref new PhoneDialOptions();
                options->Number = Str(number);
                options->DisplayName = Str(name);
                auto media = SelectDialMedia(video, rtt);
                options->Media = static_cast<PhoneCallMedia>(static_cast<int>(media));
                line->second->DialWithOptions(options);
                return true;
            }
            catch (Platform::Exception ^)
            {
                Note(L"The selected line could not dial with options");
            }
        }

        //
        // The generic phone UI has no RTT parameter. Never submit an
        // audio-only request after an RTT failure. Keep the entered number
        // until the selected line accepts DialWithOptions.
        //
        if (!rtt)
        {
            Try(
                [&]
                {
                    PhoneCallManager::ShowPhoneCallUI(Str(number), Str(name));
                    return 0;
                },
                0);
        }

        return false;
    }

    void
    DeleteCalls(std::vector<std::wstring> ids) override
    {
        auto entries = ref new Platform::Collections::Vector<PhoneCallHistoryEntry ^>();
        for (auto &id : ids)
        {
            if (m_entries.count(id))
            {
                entries->Append(m_entries[id]);
            }
        }
        if (!entries->Size)
        {
            return;
        }
        create_task(m_history->DeleteEntriesAsync(entries))
            .then(
                [this](task<void> done)
                {
                    try
                    {
                        done.get();
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                    return ReadHistory();
                },
                Here());
    }

    void
    DeleteAllCalls(GUID const &) override
    {
        std::vector<std::wstring> ids;
        for (auto &call : m_calls)
        {
            ids.push_back(call.id);
        }
        DeleteCalls(ids);
    }

    void
    MarkSeen(std::vector<std::wstring> const &ids) override
    {
        if (!m_history)
        {
            return;
        }

        auto entries = ref new Platform::Collections::Vector<PhoneCallHistoryEntry ^>();
        for (auto const &id : ids)
        {
            auto found = m_entries.find(id);
            if (found != m_entries.end())
            {
                entries->Append(found->second);
            }
        }

        if (!entries->Size)
        {
            return;
        }

        create_task(m_history->MarkEntriesAsSeenAsync(entries))
            .then(
                [this](task<void> done)
                {
                    try
                    {
                        done.get();
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                    return ReadHistory();
                },
                Here());
    }

    using Blocking =
        Windows::ApplicationModel::CommunicationBlocking::CommunicationBlockingAccessManager;

    bool
    CanBlock() override
    {
        return Try([] { return Blocking::IsBlockingActive; }, false);
    }

    // Each opening asks Windows. A failed or cancelled read leaves the action hidden.
    void
    ReadBlocked(std::wstring const &number,
                std::function<void(bool)> answer) override
    {
        if (OnlyDigits(number).empty() || !CanBlock())
        {
            return;
        }
        try
        {
            create_task(Blocking::IsBlockedNumberAsync(Str(number)))
                .then(
                    [answer](task<bool> asked)
                    {
                        bool blocked;
                        try
                        {
                            blocked = asked.get();
                        }
                        catch (Platform::Exception ^)
                        {
                            return;
                        }
                        catch (concurrency::task_canceled const &)
                        {
                            return;
                        }
                        answer(blocked);
                    },
                    Here());
        }
        catch (Platform::Exception ^)
        {
        }
    }

    // The result of launching the provider does not tell us the user's decision.
    void
    SetBlocked(std::wstring const &number,
               bool blocked) override
    {
        if (!CanBlock() || OnlyDigits(number).empty())
        {
            return;
        }
        Try(
            [&]
            {
                auto numbers = ref new Platform::Collections::Vector<String ^>{Str(number)};
                return blocked ? Blocking::ShowBlockNumbersUI(numbers)
                               : Blocking::ShowUnblockNumbersUI(numbers);
            },
            false);
    }

    void
    ShowBlockedCalls() override
    {
        if (!CanBlock())
        {
            return;
        }
        Try(
            []
            {
                Blocking::ShowBlockedCallsUI();
                return 0;
            },
            0);
    }
};

std::unique_ptr<IPhone>
CreatePhone()
{
    return std::make_unique<WindowsPhone>();
}

} // namespace CallsApp
