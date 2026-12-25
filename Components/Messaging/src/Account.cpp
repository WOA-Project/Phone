/*++

Module Name:

    Account.cpp

Abstract:

    Signing in and out, the button of the account and the settings of the sync.

    Everything that fails here is only written to the log, as in the original: the button stays as
    it was and Windows tries a failed sync again by itself.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Sync.h"
#include "Texts.h"

namespace Microsoft::Apps::Messaging
{
using namespace Windows::UI::ApplicationSettings;

static wchar_t const *const AccountId = L"AccountId";
static wchar_t const *const HasSignedOut = L"HasSignedOut";
static wchar_t const *const SyncStateByUser = L"SyncStateByUser"; // not there: never touched
static int const SwitchedOn = 1;
static int const SwitchedOff = 2;

static WUX::Media::ImageSource ^
NoPicture()
{
    return ref new WUX::Media::Imaging::BitmapImage(
        ref new WF::Uri(L"ms-appx:///Assets/GreyBox.png"));
}

static std::wstring
SavedId()
{
    auto id = dynamic_cast<String ^>(Setting(AccountId));
    return id ? Std(id) : std::wstring();
}

/*++

Routine Description:

    Runs a step of Windows that may fail without the user hearing of it.

--*/

static Task<bool>
Quietly(Task<void> step,
        wchar_t const *name)
{
    try
    {
        co_await step;
        co_return true;
    }
    catch (Platform::Exception ^error)
    {
        Note((std::wstring(name) + L" failed " + Std(error->ToString())).c_str());
    }
    co_return false;
}

Account::Account()
    : text(Std(Messaging::Text(L"SettingsPage_SignIn"))),
      image(NoPicture())
{
    if (!Sync().IsPresent())
    {
        return;
    }
    Platform::WeakReference weak(this);
    AccountsSettingsPane::GetForCurrentView()->AccountCommandsRequested +=
        ref new WF::TypedEventHandler<AccountsSettingsPane ^,
                                      AccountsSettingsPaneCommandsRequestedEventArgs ^>(
            [weak](AccountsSettingsPane ^, AccountsSettingsPaneCommandsRequestedEventArgs ^args)
            {
                if (auto self = weak.Resolve<Account>())
                {
                    Start(self->FillPane(args));
                }
            });
}

std::vector<Property> const &
Account::Properties()
{
    static std::vector<Property> const all = {
        {L"AccountText",
         [](Bindable ^of) -> Object ^ { return Str(safe_cast<Account ^>(of)->text); }},
        {L"AccountImage", [](Bindable ^of) -> Object ^ { return safe_cast<Account ^>(of)->image; }},
    };
    return all;
}

void
Account::Listen(Object ^owner,
                std::function<void()> changed)
{
    m_listeners.push_back(Listener{Platform::WeakReference(owner), std::move(changed)});
}

void
Account::Tell()
{
    Notify({L"AccountText", L"AccountImage"});
    m_listeners.erase(std::remove_if(m_listeners.begin(), m_listeners.end(), [](Listener &listener)
                                     { return !listener.owner.Resolve<Object>(); }),
                      m_listeners.end());
    auto listeners = m_listeners;
    for (auto &listener : listeners)
    {
        listener.changed();
    }
}

void
Account::Forget()
{
    SetSetting(AccountId, L"");
    signedIn = false;
    text = Std(Messaging::Text(L"SettingsPage_SignIn"));
    image = NoPicture();
    Tell();
}

/*++

Routine Description:

    Fills in the pane of Windows: the kind of account to add, or the account that can be removed.

--*/

Task<void>
Account::FillPane(AccountsSettingsPaneCommandsRequestedEventArgs ^args)
{
    auto self = this;
    auto deferral = args->GetDeferral();
    try
    {
        Platform::WeakReference weak(self);
        auto provider = co_await Sync().FindProvider(Provider::Microsoft);
        auto id = SavedId();
        if (id.empty())
        {
            args->WebAccountProviderCommands->Clear();
            args->WebAccountProviderCommands->Append(ref new WebAccountProviderCommand(
                provider, ref new WebAccountProviderCommandInvokedHandler(
                              [weak](WebAccountProviderCommand ^command)
                              {
                                  if (auto account = weak.Resolve<Account>())
                                  {
                                      Start(account->SignIn(command->WebAccountProvider));
                                  }
                              })));
            args->HeaderText = Messaging::Text(L"SettingsPage_ChooseAccountText");
        }
        else
        {
            auto known = co_await Sync().FindAccount(provider, id);
            if (known.id.empty())
            {
                self->Forget();
            }
            else
            {
                args->WebAccountCommands->Clear();
                args->WebAccountCommands->Append(ref new WebAccountCommand(
                    known.account,
                    ref new WebAccountCommandInvokedHandler(
                        [weak](WebAccountCommand ^, WebAccountInvokedArgs ^invoked)
                        {
                            auto account = weak.Resolve<Account>();
                            if (account && invoked->Action == WebAccountAction::Remove)
                            {
                                Start(account->SignOut());
                            }
                        }),
                    SupportedWebAccountActions::Remove));
                args->HeaderText = Messaging::Text(L"SettingsPage_SignOut");
            }
        }
    }
    catch (Platform::Exception ^)
    {
    }
    deferral->Complete();
}

/*++

Routine Description:

    Puts back the account of the last time. Without one the account of Windows is taken, unless the
    user has signed out here before.

--*/

Task<void>
Account::Restore()
{
    auto self = this;
    if (!Sync().IsPresent() || self->m_looking || self->signedIn)
    {
        co_return;
    }
    self->m_looking = true;
    try
    {
        auto left = dynamic_cast<Platform::IBox<bool> ^>(Setting(HasSignedOut));
        if (!SavedId().empty())
        {
            co_await self->Look(Provider::Microsoft);
        }
        else if (!left || !left->Value)
        {
            co_await self->Look(Provider::Windows);
        }
    }
    catch (Platform::Exception ^error)
    {
        Note((L"account " + Std(error->ToString())).c_str());
    }
    self->m_looking = false;
    self->m_ready = true;
}

Task<void>
Account::Look(Provider which)
{
    auto self = this;
    if (auto provider = co_await Sync().FindProvider(which))
    {
        co_await self->SignIn(provider);
    }
}

void
Account::Choose()
{
    if (m_ready)
    {
        Sync().ShowAccounts();
    }
}

Task<void>
Account::SignIn(WebAccountProvider ^provider)
{
    auto self = this;
    try
    {
        UserAccount known;
        auto id = SavedId();
        if (!id.empty())
        {
            known = co_await Sync().FindAccount(provider, id);
            if (known.id.empty())
            {
                SetSetting(HasSignedOut, true); // it was taken out of Windows
                self->Forget();
                co_return;
            }
        }
        auto account = co_await Sync().RequestAccount(provider, known);
        if (account.id.empty())
        {
            co_return;
        }
        co_await Quietly(Sync().Associate(account), L"associate");
        SetSetting(AccountId, Str(account.id));
        co_await self->Show(account);
    }
    catch (Platform::Exception ^error)
    {
        Note((L"sign in " + Std(error->ToString())).c_str());
    }
}

Task<void>
Account::Show(UserAccount account)
{
    auto self = this;
    self->signedIn = true;
    self->text = account.first.empty() && account.last.empty()
                     ? account.user
                     : Format(L"SettingsPage_AccountNameFormat", {account.first, account.last});
    self->Tell();
    try
    {
        if (auto picture = co_await Sync().Picture(account))
        {
            self->image = picture;
            self->Tell();
        }
    }
    catch (Platform::Exception ^)
    {
    }
}

Task<void>
Account::SignOut()
{
    auto self = this;
    auto id = SavedId();
    if (id.empty())
    {
        co_return;
    }
    try
    {
        auto provider = co_await Sync().FindProvider(Provider::Microsoft);
        auto known = co_await Sync().FindAccount(provider, id);
        if (!known.id.empty())
        {
            co_await Quietly(Sync().Unassociate(), L"unassociate");
            co_await Sync().SignOut(known);
        }
        SetSetting(HasSignedOut, true);
        self->Forget();
    }
    catch (Platform::Exception ^error)
    {
        Note((L"sign out " + Std(error->ToString())).c_str());
    }
}

Account ^
TheAccount()
{
    struct Holder
    {
        Account ^account = ref new Account();
    };

    return PerWindow<Holder>().account;
}

Task<bool>
IsSyncOn()
{
    auto chosen = dynamic_cast<Platform::IBox<int> ^>(Setting(SyncStateByUser));
    if (!Sync().IsPresent() || !Sync().IsAllowed() || (chosen && chosen->Value == SwitchedOff))
    {
        co_return false;
    }
    try
    {
        co_return (co_await Sync().Read()).on;
    }
    catch (Platform::Exception ^)
    {
    }
    co_return false;
}

Task<void>
TryStartSync()
{
    if (Sync().IsPresent())
    {
        co_await Quietly(Sync().StartSync(), L"start sync");
    }
}

namespace Controls
{
AccountAppBarButton::AccountAppBarButton()
{
    Loaded += ref new WUX::RoutedEventHandler(this, &AccountAppBarButton::OnLoaded);
    Click += ref new WUX::RoutedEventHandler([](Object ^, WUX::RoutedEventArgs ^)
                                             { TheAccount()->Choose(); });
}

void
AccountAppBarButton::OnLoaded(Object ^,
                              WUX::RoutedEventArgs ^)
{
    if (!DataContext || !dynamic_cast<Account ^>(DataContext))
    {
        DataContext = TheAccount();
        Platform::WeakReference weak(this);
        TheAccount()->Listen(this,
                             [weak]
                             {
                                 if (auto self = weak.Resolve<AccountAppBarButton>())
                                 {
                                     self->Draw();
                                 }
                             });
    }
    Draw();
    Start(TheAccount()->Restore());
}

void
AccountAppBarButton::Draw()
{
    auto account = TheAccount();
    WUX::VisualStateManager::GoToState(this, account->signedIn ? L"SignedIn" : L"NotSignedIn",
                                       false);
    WUX::Automation::AutomationProperties::SetName(this, Str(account->text));
}

ref class SyncWindow sealed : Bindable
{
  internal:
    SyncWindow(int of,
               wchar_t const *name)
        : span(of),
          label(Messaging::Text(name))
    {
    }

    int span;
    String ^label;

    String ^
    Representation() override
    {
        return label;
    }

    std::vector<Property> const &
    Properties() override
    {
        static std::vector<Property> const all = {
            {L"WindowLabel",
             [](Bindable ^of) -> Object ^ { return safe_cast<SyncWindow ^>(of)->label; }},
            {L"Span", [](Bindable ^of) -> Object ^ { return safe_cast<SyncWindow ^>(of)->span; }},
        };
        return all;
    }
};

namespace SyncPart
{
enum
{
    Switch = 3,
    WindowTitle = 4,
    WindowList = 5,
    Title = 6,
    MoreLink = 7,
    More = 8
};
}

CloudSyncSettings::CloudSyncSettings()
{
    LOAD(L"CloudSyncSettings");
    p.Text(SyncPart::Title, Messaging::Text(L"SettingsPage_MessagingHistoryAndSyncToggleText"));
    p.Text(SyncPart::More, Messaging::Text(L"SettingsPage_LearnMoreLinkText"));
    p.Text(SyncPart::WindowTitle, Messaging::Text(L"SettingsPage_SyncWindowListLabelText"));
    if (auto link = p.Get<WUX::Documents::Hyperlink>(SyncPart::MoreLink))
    {
        link->NavigateUri = ref new WF::Uri(L"http://go.microsoft.com/fwlink/?LinkId=746576");
    }
    if (auto toggle = p.Get<WUXC::ToggleSwitch>(SyncPart::Switch))
    {
        toggle->OnContent = Messaging::Text(L"SettingsPage_ToggleOn");
        toggle->OffContent = Messaging::Text(L"SettingsPage_ToggleOff");
        toggle->IsEnabled = Sync().IsAllowed();
        toggle->Toggled +=
            Calls<CloudSyncSettings>(this, [](CloudSyncSettings ^self) { Start(self->SetOn()); });
    }
    if (auto list = p.Get<WUXC::ComboBox>(SyncPart::WindowList))
    {
        list->Items->Append(ref new SyncWindow(0, L"SettingsPage_SyncWindowLastMonth"));
        list->Items->Append(ref new SyncWindow(1, L"SettingsPage_SyncWindowLastYear"));
        list->Items->Append(ref new SyncWindow(2, L"SettingsPage_SyncWindowAnytime"));
        Platform::WeakReference weak(this);
        list->SelectionChanged += ref new WUXC::SelectionChangedEventHandler(
            [weak](Object ^, WUXC::SelectionChangedEventArgs ^)
            {
                if (auto self = weak.Resolve<CloudSyncSettings>())
                {
                    Start(self->SetWindow());
                }
            });
    }
    Platform::WeakReference weak(this);
    TheAccount()->Listen(this,
                         [weak]
                         {
                             if (auto self = weak.Resolve<CloudSyncSettings>())
                             {
                                 self->Draw();
                             }
                         });
    Draw();
    Start(Read());
}

/*++

Routine Description:

    The settings can only be used with an account. The time to go back to is only shown while the
    sync is on.

--*/

void
CloudSyncSettings::Draw()
{
    auto signedIn = TheAccount()->signedIn;
    IsEnabled = signedIn;
    p.Show(SyncPart::WindowTitle, signedIn && m_on);
    p.Show(SyncPart::WindowList, signedIn && m_on);
}

Task<void>
CloudSyncSettings::Read()
{
    auto self = this;
    auto on = co_await IsSyncOn();
    auto window = 0;
    try
    {
        window = (co_await Sync().Read()).window;
    }
    catch (Platform::Exception ^)
    {
    }
    self->m_reading = true;
    self->m_on = on;
    self->m_window = window;
    if (auto toggle = self->p.Get<WUXC::ToggleSwitch>(SyncPart::Switch))
    {
        toggle->IsOn = on;
    }
    if (auto list = self->p.Get<WUXC::ComboBox>(SyncPart::WindowList))
    {
        list->SelectedIndex = window;
    }
    self->m_reading = false;
    self->Draw();
}

Task<void>
CloudSyncSettings::SetOn()
{
    auto self = this;
    auto toggle = self->p.Get<WUXC::ToggleSwitch>(SyncPart::Switch);
    if (self->m_reading || toggle->IsOn == self->m_on)
    {
        co_return;
    }
    self->m_on = toggle->IsOn;
    self->Draw();
    SetSetting(SyncStateByUser, self->m_on ? SwitchedOn : SwitchedOff);
    co_await Quietly(Sync().SetOn(self->m_on), L"switch sync");
}

Task<void>
CloudSyncSettings::SetWindow()
{
    auto self = this;
    auto list = self->p.Get<WUXC::ComboBox>(SyncPart::WindowList);
    if (self->m_reading || list->SelectedIndex < 0 || list->SelectedIndex == self->m_window)
    {
        co_return;
    }
    self->m_window = list->SelectedIndex;
    list->IsEnabled = false;
    co_await Quietly(Sync().SetWindow(self->m_window), L"sync window");
    list->IsEnabled = true;
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
