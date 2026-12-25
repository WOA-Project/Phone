/*++

Module Name:

    MainViewModel.cpp

Abstract:

    The main page, and the pages without one of their own.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"

namespace CallsApp
{
MainPageViewModel::MainPageViewModel()
{
    CallHistoryVM = ref new CallHistoryViewModel();
    FavoritesVM = ref new FavoritesViewModel();
    Platform::WeakReference weak(FavoritesVM);
    App()->addToSpeedDial = [weak](SpeedDial const &entry)
    {
        if (auto favorites = weak.Resolve<FavoritesViewModel>())
        {
            favorites->Add(entry);
        }
    };
    UpdateTile(UnseenMissedCallCount(), static_cast<int>(App()->VoicemailCount()));
}

std::vector<Property> const &
MainPageViewModel::Properties()
{
    static std::vector<Property> const all = {
        {L"CurrentTabIndex",
         [](Bindable ^o) -> Object ^
                                 { return safe_cast<MainPageViewModel ^>(o)->CurrentTabIndex(); },
         [](Bindable ^o, Object ^value)
         {
             if (auto index = dynamic_cast<Platform::IBox<int> ^>(value))
             {
                 safe_cast<MainPageViewModel ^>(o)->SetCurrentTabIndex(index->Value);
             }
         }},
        GET(MainPageViewModel, CallHistoryVM, vm->CallHistoryVM),
        GET(MainPageViewModel, FavoritesVM, vm->FavoritesVM),
        GET(MainPageViewModel, VisualVoicemailVM, vm->VisualVoicemailVM()),
        GET(MainPageViewModel, CallsAppVM, App()),
        GET(MainPageViewModel, UnseenMissedCallCount, vm->UnseenMissedCallCount()),
        GET(MainPageViewModel, UnheardVoicemailCount, vm->UnheardVoicemailCount()),
    };
    return all;
}

DialerPageViewModel ^
MainPageViewModel::DialerVM()
{
    if (!m_dialer)
    {
        m_dialer = ref new DialerPageViewModel();
    }
    return m_dialer;
}

VisualVoicemailViewModel ^
MainPageViewModel::VisualVoicemailVM()
{
    if (!m_voicemail)
    {
        m_voicemail = ref new VisualVoicemailViewModel();
    }
    return m_voicemail;
}

int
MainPageViewModel::UnheardVoicemailCount()
{
    return App()->IsVisualVoicemailEnabled() ? VisualVoicemailVM()->UnheardVoicemailCount() : 0;
}

TabViewModel ^
MainPageViewModel::CurrentTab()
{
    switch (static_cast<Tab>(m_tab))
    {
    case Tab::CallHistory:
        return CallHistoryVM;
    case Tab::SpeedDial:
        return FavoritesVM;
    case Tab::Dialer:
        return DialerVM();
    case Tab::VisualVoicemail:
        return VisualVoicemailVM();
    }
    return nullptr;
}

void
MainPageViewModel::SetCurrentTabIndex(int index)
{
    if (index == m_tab || index < 0)
    {
        return;
    }
    if (auto tab = CurrentTab())
    {
        tab->OnNavigatedFrom();
    }
    m_tab = index;
    if (auto tab = CurrentTab())
    {
        tab->OnNavigatedTo();
    }
    Notify({L"CurrentTabIndex", L"MainPageBrandingText", L"UnseenMissedCallCount",
            L"InCompactState", L"ShouldShowBackButton"});
}

String ^
MainPageViewModel::MainPageBrandingText()
{
    if (!ShouldShowDialer())
    {
        return L"";
    }
    return m_tab == static_cast<int>(Tab::Dialer) ? App()->DialerBrandingText()
                                                  : App()->CallHistoryBrandingText();
}

String ^
MainPageViewModel::GetPivotAutomationName(Tab tab)
{
    switch (tab)
    {
    case Tab::Dialer:
        return Text(L"IDS_DIALER_HEADER");
    case Tab::VisualVoicemail:
        return Text(L"IDS_VOICEMAIL_TITLE");
    case Tab::SpeedDial:
        return Text(L"IDS_FAVORITES_TITLE");
    default:
        return Text(L"IDS_CALLHISTORY_TITLE");
    }
}

bool
MainPageViewModel::HandleGoBack()
{
    auto tab = CurrentTab();
    return tab && tab->HandleGoBack();
}

void
MainPageViewModel::OnPhoneChanged()
{
    CallHistoryVM->OnPhoneChanged();
    FavoritesVM->OnPhoneChanged();
    if (m_dialer)
    {
        m_dialer->OnPhoneChanged();
    }
    if (m_voicemail)
    {
        m_voicemail->OnPhoneChanged();
    }
    Notify({L"MainPageBrandingText", L"ShouldShowDialer", L"UnseenMissedCallCount",
            L"UnheardVoicemailCount"});
    UpdateTile(UnseenMissedCallCount(), static_cast<int>(App()->VoicemailCount()));
}

CallDetailsPageViewModel::CallDetailsPageViewModel(CallItem ^item)
{
    Item = item;
    CallDetailsList = ref new ObjectList();
    for (auto &call : item->Group())
    {
        CallDetailsList->Append(ref new CallDetailsItem(call));
    }
}

LinkLinesPageViewModel::LinkLinesPageViewModel()
{
    linked = App()->IsInLinkedTileMode();
    ActionButtonInvoked = COMMAND(LinkLinesPageViewModel, OnAction);
    CancelButtonInvoked = COMMAND(LinkLinesPageViewModel, OnCancel);
}

static Windows::UI::Color
TileColor(size_t slot)
{
    std::vector<Line> lines;
    for (auto &line : App()->Lines())
    {
        if (line.cellular)
        {
            lines.push_back(line);
        }
    }
    if (slot < lines.size() && lines[slot].color.A)
    {
        return lines[slot].color;
    }
    return (ref new Windows::UI::ViewManagement::UISettings())
        ->GetColorValue(Windows::UI::ViewManagement::UIColorType::Accent);
}

std::vector<Property> const &
LinkLinesPageViewModel::Properties()
{
    static std::vector<Property> const all = {
        GET(LinkLinesPageViewModel, Title,
            Text(vm->linked ? L"IDS_UNLINKLINES_TITLE" : L"IDS_LINKLINES_TITLE")),
        GET(LinkLinesPageViewModel, Description,
            Text(vm->linked ? L"IDS_UNLINKLINES_DESCRIPTION" : L"IDS_LINKLINES_DESCRIPTION")),
        GET(LinkLinesPageViewModel, ActionButtonText,
            Text(vm->linked ? L"IDS_UNLINKLINES_APPBAR_BUTTON" : L"IDS_LINKLINES_APPBAR_BUTTON")),
        GET(LinkLinesPageViewModel, ActionButtonInvoked, vm->ActionButtonInvoked),
        GET(LinkLinesPageViewModel, CancelButtonInvoked, vm->CancelButtonInvoked),
        GET(LinkLinesPageViewModel, Tile1Color, TileColor(0)),
        GET(LinkLinesPageViewModel, Tile2Color, TileColor(1)),
    };
    return all;
}

void
LinkLinesPageViewModel::OnAction(Object ^)
{
    App()->SetLinked(!linked);
    Go().back();
}

PromptBeforeCallViewModel::PromptBeforeCallViewModel(std::wstring const &to,
                                                     std::wstring const &toName)
    : number(to),
      name(toName),
      line(App()->OutgoingPhoneLineId())
{
    CallButtonInvoked = ref new DelegateCommand(
        ref new ExecuteHandler(this, &PromptBeforeCallViewModel::OnCall),
        ref new CanExecuteHandler(this, &PromptBeforeCallViewModel::CanCall));
    CancelButtonInvoked = COMMAND(PromptBeforeCallViewModel, OnCancel);
}

std::vector<Property> const &
PromptBeforeCallViewModel::Properties()
{
    static std::vector<Property> const all = {
        GET(PromptBeforeCallViewModel, CallsAppVM, App()),
        {L"SelectedPhoneLineId",
         [](Bindable ^
            o) -> Object ^ { return ToGuid(safe_cast<PromptBeforeCallViewModel ^>(o)->line); },
         [](Bindable ^o, Object ^value)
         {
             if (auto id = dynamic_cast<Platform::IBox<Platform::Guid> ^>(value))
             {
                 safe_cast<PromptBeforeCallViewModel ^>(o)->line = GUID(id->Value);
             }
         }},
        {L"EditBoxText",
         [](Bindable ^
            o) -> Object ^
                      { return BoxText(Str(safe_cast<PromptBeforeCallViewModel ^>(o)->number)); },
         [](Bindable ^o, Object ^value)
         {
             auto vm = safe_cast<PromptBeforeCallViewModel ^>(o);
             auto text = As<String>(value);
             vm->number = text ? Std(text) : L"";
             vm->Notify({L"IsCallingEnabled"});
             vm->CallButtonInvoked->Changed();
         }},
        GET(PromptBeforeCallViewModel, Description,
            Str(vm->name.empty() ? Format(L"IDS_EBC_DESCRIPTION_WITH_NONAME", {})
                                 : Format(L"IDS_EBC_DESCRIPTION_WITH_NAME", {vm->name}))),
        GET(PromptBeforeCallViewModel, IsCallingEnabled, vm->CanCall(nullptr)),
        GET(PromptBeforeCallViewModel, CallButtonInvoked, vm->CallButtonInvoked),
        GET(PromptBeforeCallViewModel, CancelButtonInvoked, vm->CancelButtonInvoked),
    };
    return all;
}

void
PromptBeforeCallViewModel::OnCall(Object ^)
{
    if (IsEmpty(line))
    {
        App()->Dial(number, name);
    }
    else
    {
        Phone().Dial(line, number, name, false, false);
    }
    Go().close();
}

} // namespace CallsApp
