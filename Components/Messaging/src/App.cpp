/*++

Module Name:

    App.cpp

Abstract:

    The app: its start, its windows, links, sharing and the back button.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Notifications.h"
#include "Sync.h"
#include "Tasks.h"
#include "Texts.h"
#include "Tiles.h"
#include "TypeInfo.h"
#include "Views.h"

using namespace Windows::ApplicationModel;
using namespace Windows::ApplicationModel::Activation;

namespace Microsoft::Apps::Messaging
{
#define VIEW(Name) L"Microsoft.Apps.Messaging.Views." L#Name

using Arguments = std::map<std::wstring, std::wstring>;

static std::vector<std::wstring>
Split(std::wstring const &text)
{
    std::vector<std::wstring> parts;
    std::wstring part;
    for (auto letter : text + L",")
    {
        if (letter == L',' || letter == L';')
        {
            part = Trim(part);
            if (!part.empty())
            {
                parts.push_back(part);
            }
            part.clear();
        }
        else
        {
            part += letter;
        }
    }
    return parts;
}

static void
AddStyles(wchar_t const *source)
{
    auto styles = ref new WUX::ResourceDictionary();
    styles->Source = ref new WF::Uri(ref new String(source));
    WUX::Application::Current->Resources->MergedDictionaries->Append(styles);
}

/*++

Routine Description:

    What every window needs before its first page.

--*/

static void
PrepareWindow(WUX::FrameworkElement ^root)
{
    if (IsRightToLeft())
    {
        root->FlowDirection = WUX::FlowDirection::RightToLeft;
    }
    WUX::Window::Current->Content = root;
}

/*++

Routine Description:

    Without access to the messages there is nothing to show. The text and the button are the ones
    of the original.

--*/

static Task<void>
TellNoAccess()
{
    auto answer = co_await Ask(
        Text(L"ChatStorePrivacyFailure_Title"), Text(L"ChatStorePrivacyFailure_Content"),
        Text(L"ChatStorePrivacyFailure_PrimaryButtonText"), Text(L"CloseButtonLabel"));
    if (answer == WUXC::ContentDialogResult::Primary)
    {
        Open(L"ms-settings:privacy-messaging");
    }
}

ref class MessagingApplication sealed : WUX::Application,
                                        WUXM::IXamlMetadataProvider,
                                        WUXM::IComponentConnector
{
  internal:
    MessagingApplication()
    {
        //
        // Windows loads App.xaml by itself.
        //
    }

  public:
    virtual void
    Connect(int,
            Object ^){}

        [Windows::Foundation::Metadata::DefaultOverload] virtual WUXM::IXamlType ^GetXamlType(
            WUXI::TypeName type)
    {
        return FindType(type.Name);
    }

    virtual WUXM::IXamlType ^
    GetXamlType(String ^name)
    {
        return FindType(name);
    }

    virtual Platform::Array<WUXM::XmlnsDefinition> ^
    GetXmlnsDefinitions()
    {
        return ref new Platform::Array<WUXM::XmlnsDefinition>(0);
    }

  protected:
    virtual void
    OnLaunched(LaunchActivatedEventArgs ^args) override
    {
        auto text = args->Arguments ? Std(args->Arguments) : std::wstring();
        auto tile = args->TileId;
        Begin(
            [this, text, tile]
            {
                if (TheInbox()->SetLine(LineOfTile(tile)))
                {
                    m_host->ShowList();
                }
                OpenUri(text);
            });
    }

    virtual void
    OnActivated(IActivatedEventArgs ^args) override
    {
        std::wstring uri;
        if (args->Kind == ActivationKind::Protocol)
        {
            uri = Std(safe_cast<ProtocolActivatedEventArgs ^>(args)->Uri->RawUri);
        }
        else if (args->Kind == ActivationKind::ToastNotification)
        {
            uri = L"ms-chat:?" +
                  Std(safe_cast<ToastNotificationActivatedEventArgs ^>(args)->Argument);
        }
        Begin([this, uri] { OpenUri(uri); });
    }

    virtual void
    OnShareTargetActivated(ShareTargetActivatedEventArgs ^args) override
    {
        ::Start(ShowShare(args->ShareOperation));
    }

    virtual void
    OnBackgroundActivated(BackgroundActivatedEventArgs ^args) override
    {
        RunTask(args);
    }

  private:
    Views::SplitViewHost ^m_host;
    bool m_ready = false;
    std::function<void()> m_waiting;

    //
    // The messages and lines are read before the first page.
    //
    void
    Begin(std::function<void()> show)
    {
        if (m_host)
        {
            if (m_ready)
            {
                show();
            }
            else
            {
                m_waiting = show;
            }
            WUX::Window::Current->Activate();
            return;
        }
        AddStyles(L"ms-appx:///Styles/SharedStyles.xaml");
        AddStyles(L"ms-appx:///Microsoft.People.AutoSuggest/Themes/Generic.xaml");
        m_host = ref new Views::SplitViewHost();
        PrepareWindow(m_host);
        Windows::UI::Core::SystemNavigationManager::GetForCurrentView()->BackRequested +=
            ref new WF::EventHandler<Windows::UI::Core::BackRequestedEventArgs ^>(
                this, &MessagingApplication::OnBack);
        Resuming +=
            ref new WF::EventHandler<Object ^>([](Object ^, Object ^) { ::Start(TryStartSync()); });
        SetNavigation();
        m_waiting = show;
        WUX::Window::Current->Activate();
        WUX::Window::Current->VisibilityChanged += ref new WUX::WindowVisibilityChangedEventHandler(
            [](Object ^, Windows::UI::Core::VisibilityChangedEventArgs ^args)
            {
                if (args->Visible && TheInbox()->loaded)
                {
                    ::Start(Seen());
                }
                else if (!args->Visible)
                {
                    SetWatched(L"");
                }
            });
        ::Start(Load());
    }

    static Task<void>
    Seen()
    {
        co_await Store().MarkSeen();
        co_await UpdateBadge();
    }

    Task<void>
    Load()
    {
        auto self = this;
        auto open = false;
        try
        {
            open = co_await TheInbox()->Start();
        }
        catch (Platform::Exception ^)
        {
        }
        self->m_host->ShowMaster(VIEW(ConversationPage), nullptr);
        self->m_ready = true;
        if (!open)
        {
            co_await TellNoAccess();
            co_return;
        }
        if (auto show = std::move(self->m_waiting))
        {
            self->m_waiting = nullptr;
            show();
        }
        ::Start(PrepareTasks());
        ::Start(TryStartSync());
        TheInbox()->Listen(self->m_host,
                           [self](Change change, std::wstring const &)
                           {
                               if (change == Change::Notice)
                               {
                                   ::Start(ShowNotices());
                               }
                               else if (change == Change::Lines)
                               {
                                   ::Start(AskNumber());
                               }
                           });
        co_await Seen();
        co_await ShowNotices();
        co_await AskNumber();
    }

    static Task<void>
    PrepareTasks()
    {
        co_await RegisterTasks();
        co_await EnsureDefault();
        co_await RemovePrivateData();
    }

    static Task<void>
    ShowNotices()
    {
        for (auto &notice : Store().TakeNotices())
        {
            co_await Controls::RcsEndUserMessagePopup::ShowOne(notice);
        }
    }

    /*++

    Routine Description:

        The chat service cannot work without the number of the SIM. The original asked for it every
        five days.

    --*/

    static Task<void>
    AskNumber()
    {
        auto const asked = L"LastRcsMsisdnPromptTime";
        auto const pause = 5 * 24 * 3600 * 10000000ll;
        auto lines = co_await Store().Lines();
        auto last = dynamic_cast<Platform::IBox<long long> ^>(Setting(asked));
        if (std::none_of(lines.begin(), lines.end(),
                         [](Line const &line) { return line.service.needsNumber; }) ||
            (last && Now() - last->Value < pause))
        {
            co_return;
        }
        SetSetting(asked, ref new Platform::Box<long long>(Now()));
        if (co_await Ask(Text(L"RcsMsisdnDialog_Title"), Text(L"RcsMsisdnDialog_Content"),
                         Text(L"RcsMsisdnDialog_SignInButton"),
                         Text(L"RcsMsisdnDialog_CancelButton")) ==
            WUXC::ContentDialogResult::Primary)
        {
            Open(L"ms-settings:messaging");
        }
    }

    void
    SetNavigation()
    {
        auto host = m_host;
        auto &go = Go();
        go.chat = [host](std::wstring const &conversation)
        {
            if (TheInbox()->Current() != conversation || conversation.empty())
            {
                host->ShowDetail(VIEW(ChatPage), ref new Views::ChatRequest(conversation), true);
            }
        };
        go.compose = [host](NewMessage message)
        {
            if (message.line.empty())
            {
                message.line = TheInbox()->OnlyLine();
            }
            host->ShowDetail(VIEW(ComposePage), ref new Views::ComposeRequest(message), true);
        };
        go.search = [host] { host->ShowMaster(VIEW(SearchPage), nullptr); };
        go.settings = [host] { host->ShowDetail(VIEW(SettingsPage), nullptr, true); };
        go.tiles = [host] { host->ShowDetail(VIEW(LinkTilesPage), nullptr, true); };
        go.details = [host](MessageItem ^item)
        { host->ShowDetail(VIEW(MessageDetailsPage), item, false); };
        go.people = [host](Recipients people, std::wstring name)
        { host->ShowDetail(VIEW(GroupPage), ref new Views::PeopleRequest(people, name), false); };
        go.numbers = [host](Person person, std::function<void(std::wstring)> chosen)
        {
            host->ShowDetail(VIEW(ContactAddressesPage),
                             ref new Views::NumbersRequest(person, chosen), false);
        };
        go.viewer = [host](ContentItem ^item) { host->ShowOver(item); };
        go.back = [host] { host->Back(); };
        go.list = [host] { host->CloseDetail(); };
        go.isWide = [host] { return host->IsWide(); };
    }

    /*++

    Routine Description:

        sms:number?body=text, ms-chat:?Addresses=a,b&Body=text and the notifications of this app.
        A link never sends anything by itself.

    --*/

    void
    OpenUri(std::wstring const &uri)
    {
        auto colon = uri.find(L':');
        if (colon == std::wstring::npos)
        {
            return;
        }
        auto rest = uri.substr(colon + 1);
        auto mark = rest.find(L'?');
        auto arguments =
            ReadArguments(mark == std::wstring::npos ? std::wstring() : rest.substr(mark + 1));
        auto address = rest.substr(0, mark);
        while (!address.empty() && address[0] == L'/')
        {
            address.erase(0, 1);
        }
        try
        {
            address = Std(WF::Uri::UnescapeComponent(Str(address)));
        }
        catch (Platform::Exception ^)
        {
        }
        NewMessage message;
        message.line = arguments[L"transportid"];
        message.body = arguments[L"body"];
        if (!arguments[L"conversationid"].empty())
        {
            m_host->ShowList();
            if (!TheInbox()->Find(arguments[L"conversationid"]))
            {
                TheInbox()->SetLine(TilesLinked() ? L"" : arguments[L"transportid"]);
            }
            Go().chat(arguments[L"conversationid"]);
            return;
        }
        message.to = Split(!arguments[L"addresses"].empty()   ? arguments[L"addresses"]
                           : !arguments[L"recipient"].empty() ? arguments[L"recipient"]
                                                              : address);
        if (!message.to.empty() || !message.body.empty())
        {
            ::Start(ShowMessage(message));
        }
    }

    /*++

    Routine Description:

        A number that already has a conversation opens it, unless there is a text to put in.

    --*/

    Task<void>
    ShowMessage(NewMessage message)
    {
        if (!message.to.empty() && message.body.empty())
        {
            for (Object ^each : TheInbox()->items)
            {
                auto &people = safe_cast<ConversationItem ^>(each)->data.people;
                if (people.size() == message.to.size() &&
                    std::all_of(people.begin(), people.end(),
                                [&](std::wstring const &number)
                                {
                                    return std::any_of(message.to.begin(), message.to.end(),
                                                       [&](std::wstring const &other)
                                                       { return SameNumber(number, other); });
                                }))
                {
                    Go().chat(safe_cast<ConversationItem ^>(each)->data.id);
                    co_return;
                }
            }
        }
        Go().compose(message);
    }

    /*++

    Routine Description:

        The window for sharing has only the page for a new message.

    --*/

    Task<void>
    ShowShare(DataTransfer::ShareTarget::ShareOperation ^operation)
    {
        AddStyles(L"ms-appx:///Styles/SharedStyles.xaml");
        AddStyles(L"ms-appx:///Microsoft.People.AutoSuggest/Themes/Generic.xaml");
        auto frame = ref new WUXC::Frame();
        PrepareWindow(frame);
        WUX::Window::Current->Activate();
        auto &go = Go();
        Platform::Agile<DataTransfer::ShareTarget::ShareOperation> share(operation);
        auto done = [share] { share->ReportCompleted(); };
        go.chat = [done](std::wstring const &) { done(); };
        go.back = [frame, done]
        {
            auto page = dynamic_cast<PageBase ^>(frame->Content);
            if (!page || !page->GoBack())
            {
                done();
            }
        };
        go.list = done;
        go.compose = [](NewMessage) {};
        go.search = go.settings = go.tiles = [] {};
        go.details = [](MessageItem ^) {};
        go.people = [](Recipients, std::wstring) {};
        go.numbers = [frame](Person person, std::function<void(std::wstring)> chosen)
        {
            frame->Navigate(PageType(VIEW(ContactAddressesPage)),
                            ref new Views::NumbersRequest(person, chosen));
        };
        go.viewer = [](ContentItem ^) {};
        go.isWide = [] { return false; };
        auto open = false;
        try
        {
            if (co_await Store().Open())
            {
                CurrentLines() = co_await Store().Lines();
                open = true;
            }
        }
        catch (Platform::Exception ^)
        {
        }
        if (!open)
        {
            co_await TellNoAccess();
            operation->ReportError(Text(L"Share_Error"));
            co_return;
        }
        NewMessage message;
        message.shared = operation->Data;
        frame->Navigate(PageType(VIEW(ComposePage)), ref new Views::ComposeRequest(message));
    }

    void
    OnBack(Object ^,
           Windows::UI::Core::BackRequestedEventArgs ^args)
    {
        if (!args->Handled)
        {
            args->Handled = m_host->Back();
        }
    }
};
} // namespace Microsoft::Apps::Messaging

int
main(Platform::Array<Platform::String ^> ^)
{
    WUX::Application::Start(ref new WUX::ApplicationInitializationCallback(
        [](WUX::ApplicationInitializationCallbackParams ^)
        { ref new Microsoft::Apps::Messaging::MessagingApplication(); }));
    return 0;
}
