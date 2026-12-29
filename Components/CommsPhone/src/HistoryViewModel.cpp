/*++

Module Name:

    HistoryViewModel.cpp

Abstract:

    The call history, and the search for businesses.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"
#include "YellowPageSupport.h"

namespace CallsApp
{
YellowPageViewModel::YellowPageViewModel(YellowPageMatchType type)
    : m_type(type)
{
    Search = COMMAND(YellowPageViewModel, OnSearch);
    Description = L"";
}

void
YellowPageViewModel::SetInput(std::wstring const &input)
{
    m_input = input;
    Update();
}

/*++

Routine Description:

    Reuse the result of the first URI support check. The user can change
    the provider in Settings while the dialer or history page is cached.

--*/

void
YellowPageViewModel::CheckProvider()
{
    if (m_checking)
    {
        return;
    }

    try
    {
        if (m_checked)
        {
            m_preference = ReadYellowPagePreference();
            Update();
            return;
        }

        m_checking = true;
        Platform::WeakReference weak(this);

        QueryYellowPageSupport(false).then(
            [weak](concurrency::task<YellowPageStatus> result)
            {
                auto self = weak.Resolve<YellowPageViewModel>();

                try
                {
                    auto status = result.get();
                    if (!self)
                    {
                        return;
                    }

                    self->m_checking = false;
                    self->m_checked = true;
                    self->m_preference = status.preference;
                    self->m_available = status.available;
                    self->Update();

                    if (self->m_searchPending)
                    {
                        self->m_searchPending = false;
                        self->OnSearch(nullptr);
                    }
                }
                catch (Platform::Exception ^)
                {
                    if (self)
                    {
                        self->m_checking = false;
                        self->m_searchPending = false;
                    }

                    Note(L"Yellow page support query failed");
                }
            },
            concurrency::task_continuation_context::use_current());
    }
    catch (Platform::Exception ^)
    {
        m_checking = false;
        m_searchPending = false;
        Note(L"Yellow page support query unavailable");
    }
}

void
YellowPageViewModel::Update()
{
    IsSupported = m_available && m_preference.enabled;
    Visible = ShowYellowPageSearch(m_type, IsSupported, m_input);
    Description = L"";

    if (IsSupported)
    {
        auto const &name = m_preference.provider.name;
        Description = name.empty()
                          ? Text(L"IDS_YELLOWPAGELINKBUTTON_CONTENT_NORMAL")
                          : Str(Format(L"IDS_YELLOWPAGELINKBUTTON_CONTENT_SPECIALAPP", {name}));
    }

    Notify({L"Description", L"Visible"});
    if (changed)
    {
        changed();
    }
}

void
YellowPageViewModel::OnSearch(Object ^)
{
    using namespace Windows::System;

    if (!m_checked)
    {
        m_searchPending = true;
        CheckProvider();
        return;
    }

    try
    {
        //
        // The original command shows the system dialog only for an
        // unsupported URI. The launcher result does not select this path.
        //
        if (!m_available)
        {
            auto message = Text(L"IDS_MESSAGEBOXCONTENT_APPNOTEXIST");
            auto dialog = ref new Windows::UI::Popups::MessageDialog(message);
            dialog->ShowAsync();
            return;
        }

        m_preference = ReadYellowPagePreference();
        Update();
        if (!Visible)
        {
            return;
        }

        auto options = ref new LauncherOptions();
        if (!m_preference.provider.family.empty())
        {
            options->TargetApplicationPackageFamilyName = Str(m_preference.provider.family);
        }

        auto uri = ref new WF::Uri(Str(YellowPageUri(m_type, Escape(m_input))));
        Launcher::LaunchUriAsync(uri, options);
    }
    catch (Platform::Exception ^)
    {
        Note(L"Yellow page command unavailable");
    }
}

CallHistoryViewModel::CallHistoryViewModel()
{
    m_list = ref new ObjectList();
    m_filtered = ref new ObjectList();
    YellowPageVM = ref new YellowPageViewModel(YellowPageMatchType::String);
    YellowPageVM->changed = [weak = Platform::WeakReference(this)]
    {
        if (auto self = weak.Resolve<CallHistoryViewModel>())
        {
            self->Notify({L"YellowPageVM"});
        }
    };

    DeleteSelectedItems = ref new DelegateCommand(
        ref new ExecuteHandler(this, &CallHistoryViewModel::OnDeleteSelectedItems),
        ref new CanExecuteHandler(this, &CallHistoryViewModel::CanDelete));
    SearchInContactsApp = COMMAND(CallHistoryViewModel, OnSearchInContactsApp);
    SelectAllCallHistoryItems = COMMAND(CallHistoryViewModel, OnSelectAll);
    UnselectAllCallHistoryItems = COMMAND(CallHistoryViewModel, OnUnselectAll);
    CancelSelectionMode = COMMAND(CallHistoryViewModel, OnCancel);
    Search = COMMAND(CallHistoryViewModel, OnSearch);
    SelectCalls = COMMAND(CallHistoryViewModel, OnSelect);
    LaunchBlockedCallsApp = COMMAND(CallHistoryViewModel, OnBlockedCalls);
    LaunchRecordedCallsApp = COMMAND(CallHistoryViewModel, OnRecordedCalls);
    Fill();
}

std::vector<Property> const &
CallHistoryViewModel::Properties()
{
    static std::vector<Property> const all = {
        GET(CallHistoryViewModel, IsInSelectionMode, vm->IsInSelectionMode()),
        {L"Filter",
         [](Bindable ^
            o) -> Object ^ { return BoxText(safe_cast<CallHistoryViewModel ^>(o)->Filter()); },
         [](Bindable ^o, Object ^value)
         {
             auto text = As<String>(value);
             safe_cast<CallHistoryViewModel ^>(o)->SetFilter(text ? text : L"");
         }},
    };
    return all;
}

//
// The original list presenter supplies the same sources when it builds
// the list and when it clears missed calls on navigation.
//
struct HistorySources
{
    GUID line = App()->ListsPhoneLineId();
    bool applications = App()->CallHistoryShowsApplicationEntries();

    bool
    Includes(Call const &call) const
    {
        return IncludeHistorySource(IsEmpty(line), applications, call.application,
                                    IsEqualGUID(line, call.line) != 0);
    }
};

static int
CountMissedCalls(std::vector<std::wstring> *unseen)
{
    HistorySources sources;
    int count = 0;

    for (auto const &call : Phone().Calls())
    {
        if (call.seen || !sources.Includes(call))
        {
            continue;
        }

        if (call.kind == CallKind::Missed || call.kind == CallKind::Suppressed)
        {
            ++count;
        }

        if (unseen)
        {
            unseen->push_back(call.id);
        }
    }

    return count;
}

static std::vector<std::vector<Call>>
Groups()
{
    std::vector<std::vector<Call>> groups;
    HistorySources sources;

    for (auto &call : Phone().Calls())
    {
        if (!sources.Includes(call))
        {
            continue;
        }
        if (!groups.empty())
        {
            auto &last = groups.back().back();
            if (last.kind == call.kind && last.withheld == call.withheld && last.app == call.app &&
                (last.number == call.number || SameNumber(last.number, call.number)))
            {
                groups.back().push_back(call);
                continue;
            }
        }
        groups.push_back({call});
    }
    return groups;
}

static bool
SameItem(Object ^a,
         Object ^b)
{
    auto x = safe_cast<CallItem ^>(a), y = safe_cast<CallItem ^>(b);
    if (x->Group().size() != y->Group().size() || x->CallIdentifier != y->CallIdentifier ||
        x->CallDetails != y->CallDetails || x->IsBareCall() != y->IsBareCall())
    {
        return false;
    }
    for (size_t i = 0; i < x->Group().size(); i++)
    {
        if (x->Group()[i].id != y->Group()[i].id)
        {
            return false;
        }
    }
    return true;
}

void
CallHistoryViewModel::Fill()
{
    std::vector<Object ^> fresh;
    for (auto &group : Groups())
    {
        fresh.push_back(ref new CallHistoryItem(group));
    }
    UpdateList(m_list, fresh, SameItem);
    FillFiltered();
}

void
CallHistoryViewModel::FillFiltered()
{
    std::vector<Object ^> fresh;
    if (m_filtering || m_selecting)
    {
        for (auto &group : Groups())
        {
            size_t begin, end;
            auto &call = group[0];
            if (m_filtering && !m_filter.empty() && !FindText(call.name, m_filter, begin, end) &&
                (call.withheld || !FindText(FormatNumber(call.number), m_filter, begin, end)))
            {
                continue;
            }
            fresh.push_back(
                ref new FilteredCallItem(group, m_filtering ? m_filter : L"", m_selecting));
        }
    }
    auto filtering = m_filtering;
    UpdateList(m_filtered, fresh,
               [filtering](Object ^a, Object ^b) { return !filtering && SameItem(a, b); });
    Notify({L"IsCallHistoryListEmpty", L"ShouldShowNonCellularEmptyListPrompt",
            L"ShouldShowEmptyListText", L"EmptyListText", L"ShouldShowSearchInContactsApp",
            L"IsSearchAvailable", L"MultiSelectAvailability", L"ShouldShowSelectAllCalls",
            L"UnseenMissedCallCount"});
}

void
CallHistoryViewModel::OnPhoneChanged()
{
    Fill();
}

void
CallHistoryViewModel::OnNavigatedTo()
{
    m_active = true;
    YellowPageVM->CheckProvider();
}

void
CallHistoryViewModel::OnNavigatedFrom()
{
    std::vector<std::wstring> unseen;
    if (m_active && CountMissedCalls(&unseen))
    {
        Phone().MarkSeen(unseen);
    }

    SetFilteringOn(false);
    SetIsInSelectionMode(false);
    m_active = false;
}

bool
CallHistoryViewModel::HandleGoBack()
{
    switch (HistoryBack(m_filtering, m_selecting))
    {
    case HistoryBackAction::EndSearch:
        SetFilteringOn(false);
        return true;

    case HistoryBackAction::EndSelection:
        SetIsInSelectionMode(false);
        return true;

    default:
        return false;
    }
}

bool
CallHistoryViewModel::ShouldShowNonCellularEmptyListPrompt()
{
    return !m_filtering && !m_selecting && m_list->Size == 0 &&
           !App()->DoesLineSupportingDialExist();
}

String ^
CallHistoryViewModel::EmptyListText()
{
    return Text(m_filtering ? L"IDS_EMPTYLIST_FILTEREDCALLHISTORY" : L"IDS_EMPTYLIST_CALLHISTORY");
}

void
CallHistoryViewModel::SetFilteringOn(bool on)
{
    if (m_filtering == on)
    {
        return;
    }
    m_filtering = on;
    m_filter.clear();
    YellowPageVM->SetInput(L"");
    FillFiltered();
    Notify({L"FilteringOn", L"Filter", L"List", L"ShouldShowBackButton"});
}

void
CallHistoryViewModel::SetFilter(String ^filter)
{
    auto text = Std(filter);
    if (text == m_filter)
    {
        return;
    }
    m_filter = text;
    YellowPageVM->SetInput(text);
    FillFiltered();
    if (resetPosition)
    {
        resetPosition();
    }
}

void
CallHistoryViewModel::SetIsInSelectionMode(bool on)
{
    if (m_selecting == on)
    {
        return;
    }
    m_selecting = on;
    m_selected.clear();
    FillFiltered();
    Notify({L"IsInSelectionMode", L"List", L"ListSelectionMode", L"MultiSelectAvailability",
            L"ShouldShowSelectAllCalls", L"CanDeleteSelectedItems"});
    DeleteSelectedItems->Changed();
}

void
CallHistoryViewModel::SetSelection(WFC::IVector<Object ^> ^selection)
{
    if (!m_selecting)
    {
        return;
    }
    m_selected.assign(begin(selection), end(selection));
    Notify({L"ShouldShowSelectAllCalls", L"CanDeleteSelectedItems"});
    DeleteSelectedItems->Changed();
}

int
CallHistoryViewModel::UnseenMissedCallCount()
{
    return CountMissedCalls(nullptr);
}

void
CallHistoryViewModel::DeleteSelected()
{
    std::vector<std::wstring> ids;
    for (auto item : m_selected)
    {
        for (auto &call : safe_cast<CallItem ^>(item)->Group())
        {
            ids.push_back(call.id);
        }
    }
    SetIsInSelectionMode(false);
    Phone().DeleteCalls(ids);
}

void
CallHistoryViewModel::OnDeleteSelectedItems(Object ^)
{
    if (m_selected.size() < m_filtered->Size)
    {
        DeleteSelected();
        return;
    }
    Platform::WeakReference weak(this);
    AskToDelete(L"IDS_DELETESELECTED_CONFIRMATION_TITLE", L"IDS_DELETESELECTED_CONFIRMATION",
                L"IDS_DELETESELECTED_CONFIRM", L"IDS_DELETESELECTED_CANCEL",
                [weak]
                {
                    if (auto self = weak.Resolve<CallHistoryViewModel>())
                    {
                        self->DeleteSelected();
                    }
                });
}

void
CallHistoryViewModel::OnSearchInContactsApp(Object ^)
{
    Launch(L"ms-people:search?SearchString=" + Escape(m_filter));
}

void
CallHistoryViewModel::OnRecordedCalls(Object ^)
{
    Launch(L"ms-callrecording:");
}

} // namespace CallsApp
