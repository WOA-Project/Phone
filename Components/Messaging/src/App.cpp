/*++

Module Name:

    App.cpp

Abstract:

    The app: its start, its windows, links, sharing and the back button.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Notifications.h"
#include "ProtocolRoute.h"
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

    A tagged startup failure owns the activation window. Do not construct
    the inbox or consume a share operation on that path.

--*/

static Task<bool>
InitializeWindow(IActivatedEventArgs ^args)
{
    auto error = co_await OpenForegroundStores();
    if (!error)
    {
        co_return true;
    }

    auto window = WUX::Window::Current;
    window->Content = ref new ErrorPage(*error);
    window->Activate();

    auto provider = dynamic_cast<IViewSwitcherProvider ^>(args);
    auto switcher = provider ? provider->ViewSwitcher : nullptr;
    if (switcher)
    {
        auto view = Windows::UI::ViewManagement::ApplicationView::GetForCurrentView();
        co_await switcher->ShowAsStandaloneAsync(view->Id);
    }

    co_return false;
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
            Object ^)
    {
    }

    [Windows::Foundation::Metadata::DefaultOverload]
    virtual WUXM::IXamlType ^
    GetXamlType(WUXI::TypeName type)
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
        auto show = [this, text, tile]
        {
            if (TheInbox()->SetLine(LineOfTile(tile)))
            {
                m_host->ShowList();
            }
            OpenUri(text, false);
        };

        ::Start(Begin(args, show, args->PreviousExecutionState));
    }

    virtual void
    OnActivated(IActivatedEventArgs ^args) override
    {
        std::wstring uri;
        bool const protocol = args->Kind == ActivationKind::Protocol;

        if (protocol)
        {
            uri = Std(safe_cast<ProtocolActivatedEventArgs ^>(args)->Uri->RawUri);
        }
        else if (args->Kind == ActivationKind::ToastNotification)
        {
            uri = L"ms-chat:?" +
                  Std(safe_cast<ToastNotificationActivatedEventArgs ^>(args)->Argument);
        }

        ::Start(Begin(args, [this, uri, protocol] { OpenUri(uri, protocol); }));
    }

    virtual void
    OnShareTargetActivated(ShareTargetActivatedEventArgs ^args) override
    {
        ::Start(ShowShare(args));
    }

    virtual void
    OnBackgroundActivated(BackgroundActivatedEventArgs ^args) override
    {
        RunTask(args);
    }

  private:
    Views::SplitViewHost ^m_host;
    bool m_ready = false;
    unsigned long long m_activation = 0;
    std::function<void()> m_waiting;

    //
    // The messages and lines are read before the first page.
    //
    Task<void>
    Begin(IActivatedEventArgs ^args,
          std::function<void()> show,
          ApplicationExecutionState previous = ApplicationExecutionState::Running)
    {
        if (!co_await InitializeWindow(args))
        {
            co_return;
        }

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
            co_return;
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
        ::Start(Load(previous));
    }

    static Task<void>
    Seen()
    {
        co_await Store().MarkSeen();
        co_await UpdateBadge();
    }

    Task<void>
    Load(ApplicationExecutionState previous)
    {
        auto self = this;
        co_await TheInbox()->Start();

        self->m_host->ShowMaster(VIEW(ConversationPage), nullptr);
        self->m_ready = true;

        if (auto show = std::move(self->m_waiting))
        {
            self->m_waiting = nullptr;
            show();
        }
        ::Start(PrepareTasks(previous));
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
    PrepareTasks(ApplicationExecutionState previous)
    {
        co_await RegisterTasks();
        co_await EnsureDefault();
        co_await RemovePrivateData();
        co_await Controls::LimitedCapabilityDialog::ShowIfNeeded(previous);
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

    static void
    ShowChat(Views::SplitViewHost ^host,
             std::wstring const &conversation,
             std::wstring const &body,
             std::wstring const &transport = L"",
             std::wstring const &messageId = L"")
    {
        if (TheInbox()->Current() != conversation || conversation.empty())
        {
            auto request = ref new Views::ChatRequest(conversation, body, transport, messageId);
            host->ShowDetail(VIEW(ChatPage), request, true);
        }
    }

    void
    SetNavigation()
    {
        auto host = m_host;
        auto &go = Go();
        go.chat = [host](std::wstring const &conversation) { ShowChat(host, conversation, L""); };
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

        sms:number?body=text, ms-chat:?Addresses=a_b&Body=text and the notifications of this app.
        A link never sends anything by itself.

    --*/

    void
    OpenUri(std::wstring const &uri,
            bool protocol)
    {
        ++m_activation;

        auto colon = uri.find(L':');
        if (colon == std::wstring::npos)
        {
            return;
        }

        auto rest = uri.substr(colon + 1);
        if (protocol)
        {
            rest = rest.substr(0, rest.find(L'#'));
        }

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

        //
        // The protocol path has its own set of navigation keys. A toast also uses ms-chat
        // internally, but carries the id of the conversation that raised it.
        //
        if (protocol)
        {
            auto scheme = uri.substr(0, colon);
            for (auto &letter : scheme)
            {
                letter = towlower(letter);
            }

            arguments = ProtocolArguments(scheme, address, arguments);

            switch (RouteForArguments(arguments))
            {
            case ProtocolRoute::Message:
                ::Start(OpenMessageId(arguments.at(L"messageid"), arguments[L"body"],
                                      arguments[L"transportid"], m_activation));
                return;

            case ProtocolRoute::Contact:
                ::Start(OpenContactId(arguments.at(L"contactid"), arguments[L"body"],
                                      arguments[L"transportid"], m_activation));
                return;

            case ProtocolRoute::List:
                m_host->ShowList();
                return;

            case ProtocolRoute::Addresses:
                break;
            }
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

        if (protocol)
        {
            message.to = ProtocolAddresses(arguments[L"addresses"]);
        }
        else
        {
            message.to = Split(!arguments[L"addresses"].empty()   ? arguments[L"addresses"]
                               : !arguments[L"recipient"].empty() ? arguments[L"recipient"]
                                                                  : address);
        }

        if (protocol || !message.to.empty() || !message.body.empty())
        {
            ::Start(ShowMessage(message, protocol, m_activation));
        }
    }

    /*++

    Routine Description:

        A message id takes precedence over the other app contract arguments. A message or its
        conversation may be gone by the time the link is opened. Return to the list in that case.

    --*/

    Task<void>
    OpenMessageId(std::wstring id,
                  std::wstring body,
                  std::wstring transport,
                  unsigned long long activation)
    {
        auto self = this;
        auto current = TheInbox()->Current();
        std::wstring conversation;

        try
        {
            auto messages = co_await Store().GetMessage(id);
            if (!messages.empty() && messages.front().id == id && activation == self->m_activation)
            {
                //
                // Follow the stored message's conversation id. A participant
                // lookup could select a different thread for the same people.
                //
                auto const &found = messages.front().conversation;
                if (!found.empty())
                {
                    auto rows = co_await Store().GetConversation(found);
                    if (!rows.empty() && rows.front().id == found && !TheInbox()->IsHidden(found))
                    {
                        conversation = rows.front().id;
                    }
                }
            }
        }
        catch (Platform::Exception ^)
        {
        }

        //
        // A later activation or a chat chosen during the store lookup owns the window.
        //
        if (activation == self->m_activation && TheInbox()->Current() == current &&
            (conversation.empty() || current != conversation))
        {
            self->m_host->ShowList();
            if (!conversation.empty())
            {
                ShowChat(self->m_host, conversation, body, transport, id);
            }
        }
    }

    /*++

    Routine Description:

        A conversation can be threaded by an aggregate contact shared by several accounts.
        Only use the individual contact id when there is no aggregate. As for MessageId, do
        not create a conversation just to find out whether there is one.

    --*/

    static Task<std::wstring>
    ContactConversation(Person person)
    {
        std::wstring conversation;
        if (!person.contact)
        {
            co_return conversation;
        }

        auto id = Std(person.contact->AggregateId);
        if (id.empty())
        {
            id = Std(person.contact->Id);
        }

        if (id.empty())
        {
            co_return conversation;
        }

        //
        // The inbox may be showing only one SIM. Read the contact thread across
        // all lines without changing the filter or creating a conversation.
        //
        auto candidate = co_await Store().FindContactThread(id);
        if (!candidate.empty() && !TheInbox()->IsHidden(candidate))
        {
            //
            // The user can delete a conversation while it is being looked up.
            // Confirm the id and its threading information before navigating.
            //
            auto rows = co_await Store().GetConversation(candidate);
            if (!rows.empty())
            {
                auto const &row = rows.front();
                auto hidden = TheInbox()->IsHidden(row.id);
                if (row.id == candidate && MatchesContactThread(id, row.contactId, row.id, hidden))
                {
                    conversation = row.id;
                }
            }
        }

        co_return conversation;
    }

    /*++

    Routine Description:

        A contact link opens its existing chat first. For a new message on a text line the
        user chooses between several phone numbers. The number page passes just the chosen
        address and the body to Compose.

    --*/

    Task<void>
    OpenContactId(std::wstring id,
                  std::wstring body,
                  std::wstring transport,
                  unsigned long long activation)
    {
        auto self = this;
        auto current = TheInbox()->Current();
        auto person = co_await Store().FindById(id);
        if (activation != self->m_activation || TheInbox()->Current() != current)
        {
            co_return;
        }

        auto conversation = co_await ContactConversation(person);
        if (activation != self->m_activation || TheInbox()->Current() != current)
        {
            co_return;
        }

        //
        // WindowsStore::Lines keeps only text transports. The protocol resolver checks
        // the default line before the pages parse the individual transport argument.
        //
        auto page = PageForContact(person.contact != nullptr, !conversation.empty(),
                                   !CurrentLines().empty(), person.numbers.size());

        switch (page)
        {
        case ContactPage::Conversation:
            self->m_host->ShowList();
            break;

        case ContactPage::Chat:
            ShowChat(self->m_host, conversation, body, transport);
            break;

        case ContactPage::ContactAddresses:
            Go().numbers(person,
                         [body](std::wstring number)
                         {
                             NewMessage message;
                             message.to.push_back(number);
                             message.body = body;
                             Go().compose(message);
                         });
            break;

        case ContactPage::Compose:
        {
            NewMessage message;
            message.body = body;
            message.line = transport;
            if (person.numbers.size() == 1)
            {
                message.to.push_back(person.numbers.front().number);
            }
            Go().compose(message);
            break;
        }
        }
    }

    /*++

    Routine Description:

        For a protocol link, resolve the conversation before passing the body to the page.
        Keep the separate compose behavior for launch arguments with text.

    --*/

    Task<void>
    ShowMessage(NewMessage message,
                bool protocol,
                unsigned long long activation)
    {
        if (protocol && !message.to.empty())
        {
            auto self = this;
            auto current = TheInbox()->Current();
            auto stillCurrent = [self, activation, current]
            {
                return activation == self->m_activation && TheInbox()->Current() == current;
            };

            //
            // The store resolves the complete participant key, including
            // conversations on other lines. The transport selects a line
            // only after the conversation has been resolved.
            //
            Message lookup;
            lookup.to = message.to;
            auto candidate = co_await Store().ConversationOf(std::move(lookup));
            if (!stillCurrent())
            {
                co_return;
            }

            std::wstring conversation;
            if (!candidate.empty() && !TheInbox()->IsHidden(candidate))
            {
                auto rows = co_await Store().GetConversation(candidate);
                if (!rows.empty())
                {
                    auto const &row = rows.front();
                    auto hidden = TheInbox()->IsHidden(row.id);
                    if (MatchesParticipantThread(candidate, row.id,
                                                 row.threadedByParticipants, hidden))
                    {
                        conversation = row.id;
                    }
                }
            }
            else if (candidate.empty() && message.to.size() == 1)
            {
                //
                // Only a miss on one address permits a further lookup
                // through the first contact returned by the reader.
                //
                auto person = co_await Store().FindByAddress(message.to.front());
                if (!stillCurrent())
                {
                    co_return;
                }

                conversation = co_await ContactConversation(person);
            }

            if (!stillCurrent())
            {
                co_return;
            }

            if (!conversation.empty() && !TheInbox()->IsHidden(conversation))
            {
                ShowChat(self->m_host, conversation, message.body, message.line);
                co_return;
            }
        }
        else if (!message.to.empty() && message.body.empty())
        {
            for (Object ^each : TheInbox()->items)
            {
                auto const &row = safe_cast<ConversationItem ^>(each)->data;
                if (TheInbox()->IsHidden(row.id))
                {
                    continue;
                }

                auto const &people = row.people;
                if (people.size() == message.to.size() &&
                    std::all_of(people.begin(), people.end(),
                                [&](std::wstring const &number)
                                {
                                    return std::any_of(message.to.begin(), message.to.end(),
                                                       [&](std::wstring const &other)
                                                       { return SameNumber(number, other); });
                                }))
                {
                    ShowChat(m_host, row.id, message.body);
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
    ShowShare(ShareTargetActivatedEventArgs ^args)
    {
        if (!co_await InitializeWindow(args))
        {
            co_return;
        }

        auto operation = args->ShareOperation;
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

        CurrentLines() = co_await Store().Lines();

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
