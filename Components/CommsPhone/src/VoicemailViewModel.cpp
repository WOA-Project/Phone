/*++

Module Name:

    VoicemailViewModel.cpp

Abstract:

    Visual voicemail.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"

namespace CallsApp
{
VisualVoicemailViewModel::VisualVoicemailViewModel()
{
    List = ref new ObjectList();
    DialVoicemail = App()->DialVoicemail;
    DeleteSelectedVoicemails = ref new DelegateCommand(
        ref new ExecuteHandler(this, &VisualVoicemailViewModel::OnDeleteSelected),
        ref new CanExecuteHandler(this, &VisualVoicemailViewModel::CanDelete));
    DeleteAll = COMMAND(VisualVoicemailViewModel, OnDeleteAll);
    SelectVoicemails = COMMAND(VisualVoicemailViewModel, OnSelect);
    CancelSelectionMode = COMMAND(VisualVoicemailViewModel, OnCancel);
    OnPhoneChanged();
}

std::vector<Property> const &
VisualVoicemailViewModel::Properties()
{
    static std::vector<Property> const all = {
        GET(VisualVoicemailViewModel, IsListEmpty, vm->IsListEmpty()),
        GET(VisualVoicemailViewModel, ShowDialVoicemailOption, vm->ShowDialVoicemailOption()),
        GET(VisualVoicemailViewModel, PasswordSetupPopupTitle,
            Text(L"IDS_VVMWIZ_TUI_SETUP_REQUIRED_TITLE")),
    };
    return all;
}

void
VisualVoicemailViewModel::OnPhoneChanged()
{
    std::vector<Object ^> fresh;
    for (auto &message : Phone().Voicemails(App()->OutgoingPhoneLineId()))
    {
        fresh.push_back(ref new VoicemailItem(message, this));
    }
    UpdateList(List, fresh,
               [](Object ^a, Object ^b)
               {
                   auto x = safe_cast<VoicemailItem ^>(a), y = safe_cast<VoicemailItem ^>(b);
                   return x->message.id == y->message.id &&
                          x->VoiceMailIdentifier == y->VoiceMailIdentifier &&
                          x->VoiceMailDetails == y->VoiceMailDetails &&
                          x->message.heard == y->message.heard;
               });
    //
    // The line asks for a password again if the one that was sent is wrong.
    //
    auto needed = Phone().NeedsVoicemailPassword(App()->OutgoingPhoneLineId());
    if (needed && !m_passwordNeeded && m_passwordSent)
    {
        passwordRefused = true;
        m_passwordAsked = m_passwordSent = false;
    }
    m_passwordNeeded = needed;
    Notify({L"IsListEmpty", L"EmptyListText", L"MultiSelectAvailability", L"UnheardVoicemailCount",
            L"HasUnseenVoicemail", L"ShowDialVoicemailOption", L"IsPasswordSetupPopupVisible"});
}

void
VisualVoicemailViewModel::OnNavigatedTo()
{
    auto line = App()->OutgoingPhoneLineId();
    Notify({L"IsPasswordSetupPopupVisible"});
    if (Phone().VoicemailNeedsDataSim(line) && !App()->Setting(L"DataAffinityPopupShown"))
    {
        App()->SetSetting(L"DataAffinityPopupShown", L"1"); // told once
        ShowMessage(Text(L"IDS_VVM_NO_DATA_AFFINITY_TITLE"),
                    Std(Text(L"IDS_VVM_NO_DATA_AFFINITY_BODY")),
                    Text(L"IDS_VVM_NO_DATA_AFFINITY_CLOSE"));
    }
    if (Phone().NeedsVoicemailWizard(line))
    {
        OpenWizard();
    }
    else
    {
        Phone().SyncVoicemail(line);
    }
}

/*++

Routine Description:

    VisualVoicemailWizard of PhoneExperiences. Once, it can be left without an answer.

--*/

void
VisualVoicemailViewModel::OpenWizard()
{
    if (m_wizardShown)
    {
        return;
    }
    m_wizardShown = true;
    auto line = Platform::Guid(App()->OutgoingPhoneLineId()).ToString();
    create_task(Windows::System::Launcher::LaunchUriAsync(
                    ref new WF::Uri(L"ms-vvmwizard:?DefaultPhoneLineId=" + line)))
        .then(
            [](concurrency::task<bool> opened)
            {
                try
                {
                    opened.get();
                }
                catch (Platform::Exception ^)
                {
                }
            });
}

void
VisualVoicemailViewModel::OnNavigatedFrom()
{
    if (stopPlaying)
    {
        stopPlaying();
    }
    SetIsInSelectionMode(false);
}

bool
VisualVoicemailViewModel::HandleGoBack()
{
    if (!m_selecting)
    {
        return false;
    }
    SetIsInSelectionMode(false);
    return true;
}

String ^
VisualVoicemailViewModel::EmptyListText()
{
    switch (Phone().VoicemailConnection(App()->OutgoingPhoneLineId()))
    {
    case 1:
        return Text(L"IDS_VVM_EMPTY_SYNCING");
    case 2:
        return Text(L"IDS_VVM_EMPTY");
    }
    return L"";
}

/*++

Routine Description:

    Messages the operator only counts.

--*/

bool
VisualVoicemailViewModel::ShowDialVoicemailOption()
{
    return App()->VoicemailCountVisibility() &&
           static_cast<int>(App()->VoicemailCount()) > UnheardVoicemailCount();
}

void
VisualVoicemailViewModel::SetIsInSelectionMode(bool on)
{
    if (m_selecting == on)
    {
        return;
    }
    if (on && stopPlaying)
    {
        stopPlaying();
    }
    m_selecting = on;
    m_selected.clear();
    Notify({L"IsInSelectionMode", L"ListSelectionMode", L"MultiSelectAvailability",
            L"DeleteSelectedVoicemailsAvailability"});
    DeleteSelectedVoicemails->Changed();
}

void
VisualVoicemailViewModel::SetSelection(WFC::IVector<Object ^> ^selection)
{
    if (!m_selecting)
    {
        return;
    }
    m_selected.assign(begin(selection), end(selection));
    Notify({L"DeleteSelectedVoicemailsAvailability"});
    DeleteSelectedVoicemails->Changed();
}

bool
VisualVoicemailViewModel::HasUnseenVoicemail()
{
    return UnheardVoicemailCount() != 0;
}

int
VisualVoicemailViewModel::UnheardVoicemailCount()
{
    int count = 0;
    for (Object ^item : List)
    {
        count += !safe_cast<VoicemailItem ^>(item)->message.heard;
    }
    return count;
}

void
VisualVoicemailViewModel::DeleteMessage(VoicemailItem ^item)
{
    auto id = item->message.id;
    auto stop = stopPlaying;
    AskToDelete(L"IDS_VVM_DELETE_CONFIRMATION_TITLE", L"IDS_VVM_DELETE_CONFIRMATION",
                L"IDS_VVM_DELETE_CONFIRM", L"IDS_VVM_DELETE_CANCEL",
                [id, stop]
                {
                    if (stop)
                    {
                        stop();
                    }
                    Phone().DeleteVoicemail(App()->OutgoingPhoneLineId(), id);
                });
}

void
VisualVoicemailViewModel::SetHeard(VoicemailItem ^item)
{
    if (item->message.heard)
    {
        return;
    }
    item->SetHeard();
    Phone().SetHeard(App()->OutgoingPhoneLineId(), item->message.id);
    Notify({L"UnheardVoicemailCount", L"HasUnseenVoicemail"});
}

bool
VisualVoicemailViewModel::IsPasswordSetupPopupVisible()
{
    return !m_passwordAsked && Phone().NeedsVoicemailPassword(App()->OutgoingPhoneLineId());
}

void
VisualVoicemailViewModel::SavePassword(String ^password)
{
    passwordRefused = !Phone().SaveVoicemailPassword(App()->OutgoingPhoneLineId(), Std(password));
    m_passwordAsked = m_passwordSent = !passwordRefused;
}

void
VisualVoicemailViewModel::OnDeleteSelected(Object ^)
{
    std::vector<std::wstring> ids;
    for (auto item : m_selected)
    {
        ids.push_back(safe_cast<VoicemailItem ^>(item)->message.id);
    }
    SetIsInSelectionMode(false);
    for (auto &id : ids)
    {
        Phone().DeleteVoicemail(App()->OutgoingPhoneLineId(), id);
    }
}

void
VisualVoicemailViewModel::OnDeleteAll(Object ^)
{
    auto stop = stopPlaying;
    AskToDelete(L"IDS_VVM_DELETELIST_CONFIRMATION_TITLE", L"IDS_VVM_DELETELIST_CONFIRMATION",
                L"IDS_VVM_DELETELIST_CONFIRM", L"IDS_VVM_DELETELIST_CANCEL",
                [stop]
                {
                    if (stop)
                    {
                        stop();
                    }
                    auto line = App()->OutgoingPhoneLineId();
                    for (auto &message : Phone().Voicemails(line))
                    {
                        Phone().DeleteVoicemail(line, message.id);
                    }
                });
}

} // namespace CallsApp
