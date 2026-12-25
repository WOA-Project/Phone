/*++

Module Name:

    HistoryViewModel.cpp

Abstract:

    The call history, and the search for businesses.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"

namespace CallsApp
{
YellowPageViewModel::YellowPageViewModel()
{
    Search = COMMAND(YellowPageViewModel, OnSearch);
    Description = L"";
}

void
YellowPageViewModel::SetInput(std::wstring const &input)
{
    m_input = input;
    auto app = App()->Setting(L"YellowPageApp");
    Visible = app && !app->IsEmpty() && !input.empty();
    if (Visible)
    {
        Description = Str(Format(L"IDS_YELLOWPAGELINKBUTTON_CONTENT_SPECIALAPP",
                                 {Std(App()->Setting(L"YellowPageAppName"))}));
    }
    Notify({L"Description", L"Visible"});
}

void
YellowPageViewModel::OnSearch(Object ^)
{
    using namespace Windows::System;
    auto options = ref new LauncherOptions();
    options->TargetApplicationPackageFamilyName = App()->Setting(L"YellowPageApp");
    Launcher::LaunchUriAsync(
        ref new WF::Uri(Str(L"ms-yellowpage:?input=" + Escape(m_input) + L"&method=" +
                            (OnlyDigits(m_input) == m_input ? L"Number" : L"T9"))),
        options);
}

CallHistoryViewModel::CallHistoryViewModel()
{
    m_list = ref new ObjectList();
    m_filtered = ref new ObjectList();
    YellowPageVM = ref new YellowPageViewModel();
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

static std::vector<std::vector<Call>>
Groups()
{
    std::vector<std::vector<Call>> groups;
    auto line = App()->ListsPhoneLineId();
    for (auto &call : Phone().Calls())
    {
        if (!IsEmpty(line) && !IsEmpty(call.line) && !IsEqualGUID(line, call.line))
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
}

void
CallHistoryViewModel::OnNavigatedFrom()
{
    SetIsInSelectionMode(false);
    SetFilteringOn(false);
    if (m_active && UnseenMissedCallCount())
    {
        Phone().MarkSeen();
    }
    m_active = false;
}

bool
CallHistoryViewModel::HandleGoBack()
{
    if (m_selecting)
    {
        SetIsInSelectionMode(false);
        return true;
    }
    if (m_filtering)
    {
        SetFilteringOn(false);
        return true;
    }
    return false;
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
    FillFiltered();
    YellowPageVM->SetInput(text);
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
    int count = 0;
    auto line = App()->ListsPhoneLineId();
    for (auto &call : Phone().Calls())
    {
        if (!call.seen && (call.kind == CallKind::Missed || call.kind == CallKind::Suppressed) &&
            (IsEmpty(line) || IsEmpty(call.line) || IsEqualGUID(line, call.line)))
        {
            count++;
        }
    }
    return count;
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
