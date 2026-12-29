/*++

Module Name:

    DialerViewModel.cpp

Abstract:

    The dialer.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"
#include "Accumulator.h"

namespace CallsApp
{
SmartDialerViewModel::SmartDialerViewModel()
{
    List = ref new ObjectList();
}

void
SmartDialerViewModel::SetFilter(std::wstring const &filter)
{
    m_filter = OnlyDigits(filter);
    Reload();
}

void
SmartDialerViewModel::Reload()
{
    std::vector<Object ^> fresh;
    std::vector<std::wstring> known;
    auto names = App()->IsSmartDialerNameMatchEnabled();
    auto add = [&](Person const &person, Number const &number)
    {
        for (auto &other : known)
        {
            if (SameNumber(other, number.number))
            {
                return;
            }
        }
        auto text = FormatNumber(number.number);
        std::vector<bool> inName, inNumber(text.size(), false);
        auto nameFound = names && FindName(person.name, m_filter, inName);
        if (!nameFound)
        {
            inName.assign(person.name.size(), false);
        }
        size_t begin, end;
        auto numberFound = FindDigits(text, m_filter, begin, end);
        if (numberFound)
        {
            std::fill(inNumber.begin() + begin, inNumber.begin() + end, true);
        }
        if (!nameFound && !numberFound)
        {
            return;
        }
        known.push_back(number.number);
        fresh.push_back(ref new SmartDialerItem(person, number, Marked(person.name, inName),
                                                Marked(text, inNumber), false));
    };
    if (!m_filter.empty())
    {
        //
        // Who was called last comes first.
        //
        for (auto &call : Phone().Calls())
        {
            if (!call.withheld && call.app.empty() && !call.number.empty())
            {
                add(Person{call.contactId, call.name}, Number{call.number, call.numberKind});
            }
        }
        for (auto &person : Phone().People())
        {
            for (auto &number : person.numbers)
            {
                add(person, number);
            }
        }
    }
    UpdateList(List, fresh, [](Object ^, Object ^) { return false; });
    Notify({L"ListEmpty"});
}

DialerPageViewModel::DialerPageViewModel()
{
    SmartDialerVM = ref new SmartDialerViewModel();
    YellowPageVM = ref new YellowPageViewModel(YellowPageMatchType::T9);
    YellowPageVM->changed = [weak = Platform::WeakReference(this)]
    {
        if (auto self = weak.Resolve<DialerPageViewModel>())
        {
            self->Notify({L"YellowPageVM", L"IsPromptTextVisible"});
        }
    };

    auto hasNumber = ref new CanExecuteHandler(this, &DialerPageViewModel::HasNumber);
    ProcessDialedKey = COMMAND(DialerPageViewModel, OnDialedKey);
    ProcessHeldKey = COMMAND(DialerPageViewModel, OnHeldKey);
    ProcessBackspace = ref new DelegateCommand(
        ref new ExecuteHandler(this, &DialerPageViewModel::OnBackspace), hasNumber);
    ProcessStringAppend =
        ref new DelegateCommand(ref new ExecuteHandler(this, &DialerPageViewModel::OnPaste),
                                ref new CanExecuteHandler(this, &DialerPageViewModel::CanPaste));
    ClearAccumulator = ref new DelegateCommand(
        ref new ExecuteHandler(this, &DialerPageViewModel::OnClear), hasNumber);
    DialAccumulator = ref new DelegateCommand(
        ref new ExecuteHandler(this, &DialerPageViewModel::OnDial), hasNumber);
    DialRealTimeTextAccumulator = ref new DelegateCommand(
        ref new ExecuteHandler(this, &DialerPageViewModel::OnDialRtt), hasNumber);
    SaveContact = ref new DelegateCommand(
        ref new ExecuteHandler(this, &DialerPageViewModel::OnSaveContact), hasNumber);
    Windows::ApplicationModel::DataTransfer::Clipboard::ContentChanged +=
        ref new WF::EventHandler<Object ^>(this, &DialerPageViewModel::OnClipboardChanged);
}

std::vector<Property> const &
DialerPageViewModel::Properties()
{
    static std::vector<Property> const all = {
        GET(DialerPageViewModel, IsPromptTextVisible, vm->IsPromptTextVisible())};
    return all;
}

void
DialerPageViewModel::OnNavigatedTo()
{
    m_active = true;
    YellowPageVM->CheckProvider();
    CheckClipboard();
}

void
DialerPageViewModel::OnNavigatedFrom()
{
    m_active = false;
    ++m_clipboardRequest;
    SetPasteNumber(L"");
    SetCompact(false);
}

void
DialerPageViewModel::OnPhoneChanged()
{
    SmartDialerVM->Reload();
    Notify({L"IsPromptTextVisible"});
}

bool
DialerPageViewModel::HandleGoBack()
{
    if (!m_compact)
    {
        return false;
    }
    SetNumber(L"");
    return true;
}

bool
DialerPageViewModel::IsPromptTextVisible()
{
    return ShowNearbyNumbersPrompt(YellowPageVM->ProviderFamily(), YellowPageVM->IsSupported,
                                   m_number.empty(), SmartDialerVM->ListEmpty());
}

void
DialerPageViewModel::SetCompact(bool on)
{
    if (m_compact == on)
    {
        return;
    }
    m_compact = on;
    Notify({L"InCompactState", L"KeypadManipulationMode"});
}

void
DialerPageViewModel::Changed()
{
    m_formatted = FormatPartial(m_number);
    if (m_number.empty())
    {
        SetCompact(false);
    }
    YellowPageVM->SetInput(m_number);
    SmartDialerVM->SetFilter(m_number);
    Notify({L"FormattedDialString", L"FormattedCursorPosition", L"ShouldShowAccumulatorText",
            L"IsPromptTextVisible"});
    ProcessBackspace->Changed();
    ClearAccumulator->Changed();
    DialAccumulator->Changed();
    DialRealTimeTextAccumulator->Changed();
    SaveContact->Changed();
    CheckClipboard();
}

void
DialerPageViewModel::SetNumber(std::wstring const &number)
{
    m_number = Accumulator::Restore(number);
    m_cursor = m_number.size();
    Changed();
}

/*++

Routine Description:

    The formatted text has the same digits, with other characters between them.

--*/

unsigned
DialerPageViewModel::FormattedCursorPosition()
{
    if (m_cursor >= m_number.size())
    {
        return static_cast<unsigned>(m_formatted.size());
    }
    size_t digits = 0, i = 0;
    for (; i < m_formatted.size() && digits < m_cursor; i++)
    {
        if (wcschr(L"0123456789+*#", m_formatted[i]))
        {
            digits++;
        }
    }
    return static_cast<unsigned>(i);
}

void
DialerPageViewModel::SetFormattedCursorPosition(unsigned position)
{
    if (position > m_formatted.size())
    {
        return;
    }

    m_cursor = OnlyDigits(m_formatted.substr(0, position)).size();
    Notify({L"FormattedCursorPosition"});
}

void
DialerPageViewModel::OnDialedKey(Object ^key)
{
    auto text = As<String>(key);
    if (!text || text->IsEmpty())
    {
        return;
    }
    auto line = App()->FindLine(App()->OutgoingPhoneLineId());
    if (!line || !line->muteKeys)
    {
        PlayKey(text->Data()[0]);
    }
    if (!Accumulator::Insert(m_number, m_cursor, Std(text)))
    {
        return;
    }

    SetCompact(true);
    m_narrate = false;
    Changed();
}

void
DialerPageViewModel::OnHeldKey(Object ^key)
{
    auto text = As<String>(key);
    if (!text)
    {
        return;
    }
    if (text == L"1" && m_number.empty())
    {
        App()->DialVoicemail->Execute(nullptr);
    }
    else
    {
        bool plus = Accumulator::UsePlus(Std(text), m_number, m_cursor);
        OnDialedKey(plus ? ref new String(L"+") : text);
    }
}

void
DialerPageViewModel::OnBackspace(Object ^)
{
    if (!m_cursor)
    {
        return;
    }
    m_number.erase(--m_cursor, 1);
    m_narrate = true;
    Changed();
    m_narrate = false;
}

void
DialerPageViewModel::OnClear(Object ^)
{
    SetNumber(L"");
}

void
DialerPageViewModel::SetPasteNumber(std::wstring const &number)
{
    bool available = !m_pasteNumber.empty();
    m_pasteNumber = number;

    if (available != !m_pasteNumber.empty())
    {
        ProcessStringAppend->Changed();
        Notify({L"CanPaste"});
    }
}

/*++

Routine Description:

    The clipboard can only be read while the window is in front.

--*/

void
DialerPageViewModel::CheckClipboard()
{
    using namespace Windows::ApplicationModel::DataTransfer;

    //
    // Drop the previous offer before starting another asynchronous read.
    // A reply from an earlier activation must never replace a newer one.
    //
    auto request = ++m_clipboardRequest;
    SetPasteNumber(L"");

    if (!m_active || !m_number.empty())
    {
        return;
    }

    try
    {
        auto content = Clipboard::GetContent();
        if (!content->Contains(StandardDataFormats::Text))
        {
            return;
        }

        create_task(content->GetTextAsync())
            .then(
                [this, request](concurrency::task<String ^> text)
                {
                    try
                    {
                        auto value = text.get();
                        if (request == m_clipboardRequest && value)
                        {
                            SetPasteNumber(Accumulator::PasteNumber(Std(value)));
                        }
                    }
                    catch (Platform::Exception ^)
                    {
                        //
                        // The source may have gone away after the format check.
                        //
                    }
                },
                concurrency::task_continuation_context::use_current());
    }
    catch (Platform::Exception ^)
    {
        //
        // A background window cannot read the clipboard.
        //
    }
}

void
DialerPageViewModel::OnPaste(Object ^)
{
    //
    // Use the same input that enabled the command. Do not fetch a different
    // number between accepting the click and updating the accumulator.
    //
    if (CanPaste(nullptr) && Accumulator::Insert(m_number, m_cursor, m_pasteNumber))
    {
        m_narrate = true;
        Changed();
        m_narrate = false;
    }
}

void
DialerPageViewModel::Dial(bool rtt)
{
    auto number = m_number;
    if (App()->Dial(number, L"", false, rtt))
    {
        SetNumber(L"");
    }
}

void
DialerPageViewModel::OnSaveContact(Object ^)
{
    Launch(L"ms-people:savetocontact?PhoneNumber=" + Escape(m_number) + L"&PhoneLineId=" +
           Escape(Std(ToGuid(App()->OutgoingPhoneLineId()).ToString())));
}

} // namespace CallsApp
