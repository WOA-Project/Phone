/*++

Module Name:

    ChatPage.cpp

Abstract:

    One conversation: its header, its messages and the box to answer in.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Notifications.h"
#include "ProtocolRoute.h"
#include "Texts.h"
#include "Views.h"

using Platform::Collections::Vector;

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
ChatHeader::ChatHeader()
{
    LOAD(L"ChatHeader");
    if (auto more = Named<WUXC::Button>(this, L"HeaderMoreButton"))
    {
        SetName(more, Messaging::Text(L"MoreButtonLabel"));
        more->Click += ref new WUX::RoutedEventHandler(this, &ChatHeader::OnMore);
    }
    if (auto title = Named<WUXC::Button>(this, L"HeaderButton"))
    {
        title->Click += ref new WUX::RoutedEventHandler(this, &ChatHeader::OnTitle);
    }
}

void
ChatHeader::Show(Recipients const &people,
                 std::wstring const &subject)
{
    m_people = people;
    m_subject = subject;
    auto items = ref new Vector<Object ^>();
    for (auto person : people)
    {
        items->Append(person);
    }
    for (auto &part : p.all)
    {
        if (auto list = dynamic_cast<WUXC::ItemsControl ^>(part.second))
        {
            list->ItemsSource = items;
        }
    }
    auto title = !subject.empty() && people.size() > 1
                     ? subject
                     : Names(people, L"ChatHeader_RecipientListDelimiter");
    if (auto block = Named<WUXC::TextBlock>(this, L"HeaderTitle"))
    {
        block->Text = Str(title);
    }
    if (auto button = Named<WUXC::Button>(this, L"HeaderButton"))
    {
        SetName(button, Str(title));
    }
}

void
ChatHeader::OnMore(Object ^sender,
                   RoutedEventArgs ^)
{
    if (beforeMenu)
    {
        beforeMenu();
    }
    if (menu)
    {
        menu->ShowAt(safe_cast<WUX::FrameworkElement ^>(sender));
    }
}

/*++

Routine Description:

    One person opens the contact card, several open the page with their names.

--*/

void
ChatHeader::OnTitle(Object ^,
                    RoutedEventArgs ^)
{
    if (m_people.size() > 1)
    {
        Go().people(m_people, m_subject);
    }
    else if (!m_people.empty())
    {
        auto person = m_people[0];
        if (person->contact && !person->contact->Id->IsEmpty())
        {
            Messaging::Open(L"ms-people:viewcontact?ContactId=" + Std(person->contact->Id));
        }
        else
        {
            Messaging::Open(L"ms-people:savetocontact?PhoneNumber=" +
                            Std(WF::Uri::EscapeComponent(Str(person->number))));
        }
    }
}
} // namespace Controls

namespace Views
{
enum
{
    Header = 4,
    BackButton = 5,
    Lines = 6,
    List = 8,
    ReplyArea = 9,
    Commands = 10,
    ForwardThem = 11,
    DeleteThem = 12,
    CancelIt = 13,
    Reply = 14,
    Typing = 15,
    MuteHint = 16,
    Progress = 17,
    HeaderMenu = 22,
    AudioCall = 23,
    VideoCall = 24,
    MuteToggle = 25,
    CreateGroup = 26,
    Leave = 27,
    DeleteAll = 28,
    SelectSome = 29,
    BlockToggle = 30,
};

static unsigned const PageSize = 40;

ChatPage::ChatPage()
    : m_messages(ref new Vector<Object ^>()),
      m_carrier(ref new Carrier())
{
    LOAD(L"ChatPage");
    for (auto name : {L"ChatLineSwitcher", L"MuteHint", L"BackButton"})
    {
        FindName(ref new String(name));
    }
    p.Text(ForwardThem, Messaging::Text(L"AppBar_ForwardSelectedMessagesButtonLabel"));
    p.Text(DeleteThem, Messaging::Text(L"AppBar_DeleteSelectedMessagesButtonLabel"));
    p.Text(CancelIt, Messaging::Text(L"AppBar_CancelButtonLabel"));
    if (auto button = p.Get<WUXC::AppBarButton>(ForwardThem))
    {
        button->Icon = Glyph(L"\xE72A");
    }
    if (auto button = p.Get<WUXC::AppBarButton>(DeleteThem))
    {
        button->Icon = Glyph(L"\xE74D");
    }
    if (auto button = p.Get<WUXC::AppBarButton>(CancelIt))
    {
        button->Icon = Glyph(L"\xE711");
    }
    p.Text(MuteHint, Messaging::Text(L"ChatPage_MuteHintText"));
    if (auto back = p.Get<WUXC::Button>(BackButton))
    {
        SetName(back, Messaging::Text(L"BackButtonLabel"));
        Platform::WeakReference button(back);
        SizeChanged += ref new WUX::SizeChangedEventHandler(
            [button](Object ^, WUX::SizeChangedEventArgs ^)
            {
                if (auto back = button.Resolve<WUXC::Button>())
                {
                    back->Visibility = ToVisibility(!Go().isWide());
                }
            });
        back->Click += Calls<ChatPage>(this, [](ChatPage ^) { Go().back(); });
    }
    p.Click(CancelIt, Calls<ChatPage>(this, [](ChatPage ^self) { self->Select(false); }));
    p.Click(ForwardThem, Calls<ChatPage>(this,
                                         [](ChatPage ^self)
                                         {
                                             auto items =
                                                 self->p.Get<MessageList>(List)->Selected();
                                             Go().compose(Messaging::Forward(items));
                                         }));
    p.Click(DeleteThem,
            Calls<ChatPage>(
                this, [](ChatPage ^self)
                { Start(self->DeleteMessages(self->p.Get<MessageList>(List)->Selected())); }));

    Platform::WeakReference weak(this);
    auto list = p.Get<MessageList>(List);
    list->Show(m_messages);
    list->selectionChanged = [weak]
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            self->UpdateCommands();
        }
    };
    list->wantOlder = [weak]
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            Start(self->LoadOlder());
        }
    };
    list->command = [weak](MessageItem ^item, wchar_t const *what)
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            self->Command(item, what);
        }
    };
    auto box = p.Get<ReplyBox>(Reply);
    box->changed = [weak]
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            self->UpdateCompose();
        }
    };
    box->send = [weak]
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            Start(self->Send());
        }
    };
    box->choose = [weak](bool sms)
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            self->m_carrier->Prefer(sms);
            self->UpdateCompose();
        }
    };
    m_carrier->changed = [weak]
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            self->UpdateCompose();
        }
    };
    if (auto lines = p.Get<LineSwitcher>(Lines))
    {
        lines->changed = [weak]
        {
            if (auto self = weak.Resolve<ChatPage>())
            {
                self->m_line = self->p.Get<LineSwitcher>(Lines)->Selected();
                self->UpdateCompose();
            }
        };
    }
    auto header = p.Get<ChatHeader>(Header);
    header->beforeMenu = [weak]
    {
        if (auto self = weak.Resolve<ChatPage>())
        {
            self->PrepareMenu();
        }
    };
    Select(false);
}

void
ChatPage::OnNavigatedTo(NavigationEventArgs ^args)
{
    auto request = dynamic_cast<ChatRequest ^>(args->Parameter);
    if (!request)
    {
        return;
    }
    m_id = request->conversation;
    m_active = true;
    TheInbox()->SetCurrent(m_id);
    Platform::WeakReference weak(this);
    TheInbox()->Listen(this,
                       [weak](Change change, std::wstring const &id)
                       {
                           if (auto self = weak.Resolve<ChatPage>())
                           {
                               self->OnChange(change, id);
                           }
                       });
    m_window = WUX::Window::Current->Activated +=
        ref new WUX::WindowActivatedEventHandler(this, &ChatPage::OnWindow);
    Start(Load(request->body, request->transport, request->searchMessageId));
}

void
ChatPage::OnNavigatedFrom(NavigationEventArgs ^)
{
    TellTyping(false);
    m_active = false;
    m_blockMenu.Cancel();
    Start(Store().Watch(L""));
    WUX::Window::Current->Activated -= m_window;
    if (TheInbox()->Current() == m_id)
    {
        TheInbox()->SetCurrent(L"");
        SetWatched(L"");
    }
    Start(KeepDraft());
}

void
ChatPage::OnWindow(Object ^,
                   Windows::UI::Core::WindowActivatedEventArgs ^args)
{
    if (args->WindowActivationState != Windows::UI::Core::CoreWindowActivationState::Deactivated)
    {
        MarkRead();
    }
    else
    {
        SetWatched(L"");
    }
}

void
ChatPage::MarkRead()
{
    using Windows::UI::Core::CoreWindowActivationMode;
    if (m_active && WUX::Window::Current->CoreWindow->Visible &&
        WUX::Window::Current->CoreWindow->ActivationMode != CoreWindowActivationMode::Deactivated)
    {
        SetWatched(m_id);
        RemoveMessages(m_id);
        Start(Store().MarkRead(m_id));
    }
}

Task<void>
ChatPage::Load(std::wstring body,
               std::wstring transport,
               std::wstring searchMessageId)
{
    auto self = this;
    self->m_loading = true;
    auto const conversationId = self->m_id;
    auto current = [self, conversationId]
    {
        return self->m_active && self->m_id == conversationId &&
               TheInbox()->Current() == conversationId && !TheInbox()->IsHidden(conversationId);
    };

    self->m_conversation = TheInbox()->Find(conversationId);
    if (!self->m_conversation)
    {
        auto found = co_await Store().GetConversation(conversationId);
        if (!current())
        {
            co_return;
        }

        if (found.empty() || found.front().id != conversationId)
        {
            self->m_loading = false;
            Go().list();
            co_return;
        }
        self->m_conversation = ref new ConversationItem(found[0]);
        co_await self->m_conversation->Refresh();
        if (!current())
        {
            co_return;
        }
    }

    for (auto person : self->m_conversation->people)
    {
        person->PropertyChanged += ref new WUXD::PropertyChangedEventHandler(
            [weak = Platform::WeakReference(self)](Object ^, WUXD::PropertyChangedEventArgs ^)
            {
                if (auto self = weak.Resolve<ChatPage>())
                {
                    self->ShowHeader();
                }
            });
    }
    self->ShowHeader();
    auto group = self->m_conversation->people.size() > 1;

    //
    // Keep MessageId while following the reader through the conversation.
    // Wait for the matching batch before populating the reply box. Another
    // page may own the window by the time the reader returns.
    //
    auto const count = searchMessageId.empty() ? PageSize : MessageSearchBatchSize;
    std::wstring after;
    std::vector<Message> messages;

    for (;;)
    {
        auto batch = co_await Store().Messages(conversationId, after, count);
        if (!current())
        {
            co_return;
        }

        self->m_all = batch.size() < count;
        if (!AppendMessageBatch(searchMessageId, messages, std::move(batch)))
        {
            break;
        }

        after = messages.back().id;
    }

    //
    // The draft is independent of the search position. If the match
    // came early, check the rest of the usual first page for a draft.
    // Do not add any older bubbles from that read to the search batch.
    //
    auto draft = [](Message const &message) { return message.status == ChatMessageStatus::Draft; };
    if (!searchMessageId.empty() && !self->m_all && !messages.empty() &&
        messages.size() < PageSize && !messages.back().id.empty() &&
        std::none_of(messages.begin(), messages.end(), draft))
    {
        auto remaining = PageSize - static_cast<unsigned>(messages.size());
        auto older = co_await Store().Messages(conversationId, messages.back().id, remaining);
        if (!current())
        {
            co_return;
        }

        auto found = std::find_if(older.begin(), older.end(), draft);
        if (found != older.end())
        {
            messages.push_back(std::move(*found));
        }
    }

    auto box = self->p.Get<ReplyBox>(Reply);
    bool hasDraft = false;

    for (auto &message : messages)
    {
        if (message.status == ChatMessageStatus::Draft)
        {
            hasDraft = true;
            if (self->m_draft.empty() && box->IsEmpty() && box->Text().empty())
            {
                self->m_draft = message.id;
                box->SetText(message.body);
                for (auto &attachment : message.attachments)
                {
                    box->Add(attachment);
                }
            }
            continue;
        }
        if (self->Shows(message))
        {
            self->m_messages->Append(ref new MessageItem(message, group));
        }
    }

    //
    // A stored draft takes precedence over the link. Wait for the draft read to finish
    // before setting the initial text, while typing notifications are still suppressed.
    //
    if (self->m_active && !body.empty() &&
        UseProtocolBody(body, hasDraft, box->IsEmpty(), box->Text()))
    {
        box->SetText(body);
    }

    //
    // Transport ids can disappear while the messages are read. Only use a line
    // still present in the switcher and keep a selection made during the read.
    //
    self->m_line = InitialChatLine(self->m_line, transport, messages,
                                   [](std::wstring const &id) { return FindLine(id) != nullptr; });

    if (self->m_line.empty() && !CurrentLines().empty())
    {
        self->m_line = CurrentLines()[0].id;
    }
    if (auto lines = self->p.Get<LineSwitcher>(Lines))
    {
        lines->Fill(self->m_line);
        lines->Visibility = ToVisibility(CurrentLines().size() > 1);
    }
    self->m_loading = false;
    self->UpdateCompose();

    if (current() && !searchMessageId.empty())
    {
        if (auto match = self->Find(searchMessageId))
        {
            self->p.Get<MessageList>(List)->ScrollTo(match);
        }
    }

    self->MarkRead();
    if (self->m_active)
    {
        co_await Store().Watch(self->m_id);
    }
}

/*++

Routine Description:

    Only one person is told that the user types, as in the original. That is repeated while it goes
    on, the other phone forgets it after a while.

--*/

void
ChatPage::TellTyping(bool typing)
{
    auto running = m_typing && m_typing->IsEnabled;
    if (!m_conversation || m_conversation->people.size() != 1 || (!typing && !running))
    {
        return;
    }
    auto line = FindLine(m_line);
    auto pause = (line ? line->service.composingSeconds : 15) * 10000000ll;
    if (!m_typing)
    {
        m_typing = ref new WUX::DispatcherTimer();
        Platform::WeakReference weak(this);
        m_typing->Tick += ref new WF::EventHandler<Object ^>(
            [weak](Object ^, Object ^)
            {
                if (auto self = weak.Resolve<ChatPage>())
                {
                    self->TellTyping(false);
                }
            });
    }
    m_typing->Stop();
    if (typing)
    {
        m_typing->Interval = WF::TimeSpan{pause};
        m_typing->Start();
    }
    if (!typing || !running || Now() - m_told >= pause)
    {
        m_told = Now();
        Start(Store().TellTyping(m_line, m_conversation->data.people[0], typing));
    }
}

void
ChatPage::ShowTyping()
{
    auto numbers = Store().Typing();
    if (!numbers.empty())
    {
        FindName(L"TypingIndicator");
    }
    auto block = p.Get<WUXC::TextBlock>(Typing);
    if (!block)
    {
        return;
    }
    block->Visibility = ToVisibility(!numbers.empty());
    if (numbers.empty())
    {
        return;
    }
    auto text = Std(Messaging::Text(L"ChatPage_MultiplePeopleTypingIndicatorText"));
    if (numbers.size() == 1)
    {
        auto name = FormatNumber(numbers[0]);
        for (auto person : m_conversation->people)
        {
            if (SameNumber(person->number, numbers[0]))
            {
                name = person->name;
            }
        }
        text = Format(L"ChatPage_TypingIndicatorTextFormat", {name});
    }
    if (Std(block->Text) != text)
    {
        block->Text = Str(text);
        Announce(this, block->Text);
    }
}

long long
ChatPage::Unanswered()
{
    for (Object ^each : m_messages)
    {
        auto &message = safe_cast<MessageItem ^>(each)->data;
        if (message.rcs && message.incoming)
        {
            break;
        }
        if (message.rcs && message.kind == MessageKind::Standard)
        {
            return message.status == ChatMessageStatus::Sent && message.delivered.empty()
                       ? message.time
                       : 0;
        }
    }
    return 0;
}

/*++

Routine Description:

    The last news about the user in a group says whether the user is still in it. There is no text
    for joining, so that is not shown.

--*/

bool
ChatPage::Shows(Message const &message)
{
    if ((message.kind == MessageKind::Joined || message.kind == MessageKind::Left) &&
        message.time >= m_newsTime)
    {
        m_newsTime = message.time;
        m_left = message.kind == MessageKind::Left;
    }
    return message.status != ChatMessageStatus::Draft && message.kind != MessageKind::Joined;
}

Task<void>
ChatPage::LoadOlder()
{
    auto self = this;
    if (self->m_loading || self->m_all || !self->m_messages->Size)
    {
        co_return;
    }
    self->m_loading = true;
    auto last = safe_cast<MessageItem ^>(self->m_messages->GetAt(self->m_messages->Size - 1));
    auto messages = co_await Store().Messages(self->m_id, last->data.id, PageSize);
    self->m_all = messages.empty();
    for (auto &message : messages)
    {
        if (self->Shows(message) && !self->Find(message.id))
        {
            self->m_messages->Append(
                ref new MessageItem(message, self->m_conversation->people.size() > 1));
        }
    }
    self->m_loading = false;
}

MessageItem ^
ChatPage::Find(std::wstring const &id)
{
    for (Object ^each : m_messages)
    {
        auto item = safe_cast<MessageItem ^>(each);
        if (item->data.id == id)
        {
            return item;
        }
    }
    return nullptr;
}

/*++

Routine Description:

    Puts new messages where their time belongs, which is nearly always the bottom.

--*/

Task<void>
ChatPage::LoadNewer()
{
    auto self = this;
    auto messages = co_await Store().Messages(self->m_id, L"", PageSize);
    for (auto i = messages.size(); i-- > 0;)
    {
        auto &message = messages[i];
        if (!self->Shows(message) || self->Find(message.id))
        {
            continue;
        }
        unsigned at = 0;
        while (at < self->m_messages->Size &&
               safe_cast<MessageItem ^>(self->m_messages->GetAt(at))->data.time > message.time)
        {
            at++;
        }
        if (at == self->m_messages->Size && at && !self->m_all)
        {
            continue; // it comes with the older ones
        }
        auto item = ref new MessageItem(message, self->m_conversation->people.size() > 1);
        self->m_messages->InsertAt(at, item);
        if (message.incoming)
        {
            Announce(self, item->Representation());
        }
    }
    self->MarkRead();
}

Task<void>
ChatPage::UpdateMessage(std::wstring id)
{
    auto self = this;
    auto item = self->Find(id);
    if (!item)
    {
        co_await self->LoadNewer();
        co_return;
    }
    auto found = co_await Store().GetMessage(id);
    if (!found.empty())
    {
        item->Set(found[0]);
    }
}

void
ChatPage::OnChange(Change change,
                   std::wstring const &id)
{
    if (!m_active || !m_conversation)
    {
        return;
    }
    switch (change)
    {
    case Change::Message:
        Start(UpdateMessage(id));
        break;
    case Change::MessageGone:
        if (auto item = Find(id))
        {
            unsigned at;
            if (m_messages->IndexOf(item, &at))
            {
                m_messages->RemoveAt(at);
            }
        }
        break;
    case Change::All:
        Start(LoadNewer());
        break;
    case Change::Conversation:
        if (auto fresh = TheInbox()->Find(m_id))
        {
            if (fresh != m_conversation)
            {
                m_blockMenu.Cancel();
                p.Show(BlockToggle, false);
            }
            m_conversation = fresh;
            Platform::WeakReference weak(this);
            Start(TheInbox()->Refresh().then(
                [weak]
                {
                    if (auto self = weak.Resolve<ChatPage>())
                    {
                        self->ShowHeader();
                    }
                },
                concurrency::task_continuation_context::use_current()));
        }
        break;
    case Change::ConversationGone:
        if (id == m_id)
        {
            Go().list();
        }
        break;
    case Change::Typing:
        if (id == m_id)
        {
            ShowTyping();
        }
        break;
    case Change::Clock:
        for (Object ^each : m_messages)
        {
            auto item = safe_cast<MessageItem ^>(each);
            item->Set(item->data);
        }
        break;
    case Change::Lines:
        m_carrier->Forget();
        UpdateCompose();
        if (auto lines = p.Get<LineSwitcher>(Lines))
        {
            lines->Fill(m_line);
            lines->Visibility = ToVisibility(CurrentLines().size() > 1);
        }
        break;
    }
}

void
ChatPage::ShowHeader()
{
    p.Get<ChatHeader>(Header)->Show(m_conversation->people, m_conversation->data.subject);
    p.Show(MuteHint, m_conversation->data.muted);
    auto &people = m_conversation->people;
    if (auto button = dynamic_cast<WUXC::Button ^>(FindName(L"AppBarMenuItemSwitchNumber")))
    {
        if (!m_numbers)
        {
            m_numbers = ref new WUXC::MenuFlyout();
            SetName(button, Messaging::Text(L"AppBar_SwitchNumberMenuItemLabel"));
            button->Click +=
                Calls<ChatPage>(this, [](ChatPage ^self) { Start(self->SwitchNumber()); });
        }
        button->Visibility = ToVisibility(people.size() == 1 && people[0]->contact &&
                                          people[0]->contact->Phones->Size > 1);
    }
}

/*++

Routine Description:

    Another number of the same contact has a conversation of its own.

--*/

Task<void>
ChatPage::SwitchNumber()
{
    auto self = this;
    auto line = self->m_line;
    auto person = co_await Store().Find(self->m_conversation->people[0]->number);
    self->m_numbers->Items->Clear();
    for (auto &number : person.numbers)
    {
        auto item = ref new WUXC::ToggleMenuFlyoutItem();
        item->Text = Str(
            Format(L"SwitchNumberMenu_AddressFormat", {FormatNumber(number.number), number.label}));
        item->IsChecked = SameNumber(number.number, self->m_conversation->people[0]->number);
        Message message;
        message.line = line;
        message.to = {OnlyDigits(number.number)};
        item->Click += ref new WUX::RoutedEventHandler(
            [message](Object ^, RoutedEventArgs ^)
            {
                Start(Store().ConversationOf(message).then([](std::wstring conversation)
                                                           { Go().chat(conversation); }));
            });
        self->m_numbers->Items->Append(item);
    }
    self->m_numbers->ShowAt(
        dynamic_cast<WUX::FrameworkElement ^>(self->FindName(L"AppBarMenuItemSwitchNumber")));
}

void
ChatPage::PrepareMenu()
{
    auto header = p.Get<ChatHeader>(Header);
    if (!header->menu)
    {
        FindName(L"HeaderFlyout");
        header->menu = p.Get<WUXC::MenuFlyout>(HeaderMenu);
        if (!header->menu)
        {
            header->menu = dynamic_cast<WUXC::MenuFlyout ^>(header->ContextFlyout);
        }
        if (!header->menu)
        {
            return;
        }
        header->ContextFlyout = nullptr;
        p.Text(AudioCall, Messaging::Text(L"AppBar_AudioEscalationCommandLabel"));
        p.Text(CreateGroup, Messaging::Text(L"AppBar_CreateGroupConversationCommandLabel"));
        p.Text(DeleteAll, Messaging::Text(L"AppBar_DeleteConversationCommandLabel"));
        p.Text(SelectSome, Messaging::Text(L"AppBar_SelectMessagesCommandLabel"));
        p.Text(VideoCall, Messaging::Text(L"AppBar_VideoEscalationCommandLabel"));
        p.Text(Leave, Messaging::Text(L"AppBar_LeaveConversationCommandLabel"));
        p.Click(Leave, Calls<ChatPage>(this, [](ChatPage ^self)
                                       { Start(Store().LeaveGroup(self->m_id)); }));
        p.Click(AudioCall,
                Calls<ChatPage>(this, [](ChatPage ^self) { Start(self->StartCall(false)); }));
        p.Click(VideoCall,
                Calls<ChatPage>(this, [](ChatPage ^self) { Start(self->StartCall(true)); }));
        p.Click(MuteToggle,
                Calls<ChatPage>(
                    this, [](ChatPage ^self)
                    { Start(Store().Mute(self->m_id, !self->m_conversation->data.muted)); }));
        p.Click(CreateGroup, Calls<ChatPage>(this,
                                             [](ChatPage ^self)
                                             {
                                                 NewMessage message;
                                                 message.to = self->m_conversation->data.people;
                                                 message.line = self->m_line;
                                                 Go().compose(message);
                                             }));
        p.Click(DeleteAll,
                Calls<ChatPage>(this,
                                [](ChatPage ^self)
                                {
                                    auto id = self->m_id;
                                    Ask(Messaging::Text(L"DeleteThread_Title"), L"",
                                        Messaging::Text(L"DeleteThread_DeleteButton"),
                                        Messaging::Text(L"DeleteThread_CancelButton"))
                                        .then(
                                            [self, id](WUXC::ContentDialogResult answer)
                                            {
                                                if (answer == WUXC::ContentDialogResult::Primary)
                                                {
                                                    self->p.Get<ReplyBox>(Reply)->Clear();
                                                    self->m_draft.clear();
                                                    Go().list();
                                                    Start(Store().DeleteConversation(id));
                                                }
                                            },
                                            concurrency::task_continuation_context::use_current());
                                }));
        p.Click(SelectSome, Calls<ChatPage>(this, [](ChatPage ^self) { self->Select(true); }));
        p.Click(BlockToggle, Calls<ChatPage>(this,
                                             [](ChatPage ^self)
                                             {
                                                 if (!self->m_active || !self->m_conversation)
                                                 {
                                                     return;
                                                 }
                                                 auto &people = self->m_conversation->people;
                                                 bool block;
                                                 if (people.size() == 1 &&
                                                     self->m_blockMenu.Take(block, people[0]->number))
                                                 {
                                                     Start(RequestBlock(people[0], block));
                                                 }
                                             }));
    }
    auto &people = m_conversation->people;
    auto one = people.size() == 1 && IsNumber(people[0]->number);
    p.Show(AudioCall, one);
    auto line = FindLine(m_line);
    p.Show(VideoCall, one && line && line->video);
    p.Enable(VideoCall, false);
    if (one && line && line->video)
    {
        Platform::WeakReference weak(this);
        Start(Store()
                  .CanSee(m_line, people[0]->number)
                  .then(
                      [weak](bool able)
                      {
                          if (auto self = weak.Resolve<ChatPage>())
                          {
                              self->p.Enable(VideoCall, able);
                          }
                      },
                      concurrency::task_continuation_context::use_current()));
    }
    p.Show(CreateGroup, one);
    p.Show(Leave, m_conversation->data.group && line && line->service.active &&
                      line->service.groups && !m_left);
    p.Text(MuteToggle, Messaging::Text(m_conversation->data.muted ? L"AppBar_UnmuteCommandLabel"
                                                                  : L"AppBar_MuteCommandLabel"));
    p.Show(BlockToggle, false);
    m_blockMenu.Cancel();
    if (one)
    {
        auto person = people[0];
        auto request = m_blockMenu.Begin(person->number);
        Platform::WeakReference weak(this);
        Start(Store()
                  .BlockingState(person->number)
                  .then(
                      [weak, person, request](BlockState state)
                      {
                          auto self = weak.Resolve<ChatPage>();
                          if (!self || !self->m_active || state == BlockState::Unknown ||
                              !self->m_conversation || self->m_conversation->people.size() != 1 ||
                              self->m_conversation->people[0] != person || !Store().CanBlock())
                          {
                              return;
                          }
                          auto blocked = state == BlockState::Blocked;
                          if (!self->m_blockMenu.Answer(request, blocked, person->number))
                          {
                              return;
                          }
                          self->p.Text(
                              BlockToggle,
                              Messaging::Text(person->contact
                                                  ? (blocked ? L"MessageItem_UnblockContactLabel"
                                                             : L"MessageItem_BlockContactLabel")
                                                  : (blocked ? L"MessageItem_UnblockNumberLabel"
                                                             : L"MessageItem_BlockNumberLabel")));
                          self->p.Show(BlockToggle, true);
                      },
                      concurrency::task_continuation_context::use_current()));
    }
}

/*++

Routine Description:

    Calls from the line that the conversation uses. Without one Windows picks the app for calls.

--*/

Task<void>
ChatPage::StartCall(bool video)
{
    auto &people = m_conversation->people;
    if (people.empty())
    {
        co_return;
    }
    auto number = OnlyDigits(people[0]->number);
    if (!co_await Store().Call(m_line, number, video) && !video)
    {
        Messaging::Open(L"tel:" + number);
    }
}

void
ChatPage::Select(bool on)
{
    m_blockMenu.Cancel();
    if (on != m_selecting)
    {
        Announce(this, Messaging::Text(on ? L"Multiselect_Mode_On_Announcement"
                                          : L"Multiselect_Mode_Off_Announcement"));
    }
    m_selecting = on;
    p.Get<MessageList>(List)->Select(on);
    p.Show(ReplyArea, true);
    p.Show(Reply, !on);
    p.Show(Commands, on);
    UpdateCommands();
}

void
ChatPage::UpdateCommands()
{
    auto items = p.Get<MessageList>(List)->Selected();
    auto forward = !items.empty();
    for (auto item : items)
    {
        forward = forward && !item->data.noForward;
    }
    p.Enable(ForwardThem, forward);
    p.Enable(DeleteThem, !items.empty());
}

bool
ChatPage::GoBack()
{
    if (m_selecting)
    {
        Select(false);
        return true;
    }
    return p.Get<ReplyBox>(Reply)->ClosePicker();
}

Message
ChatPage::Compose()
{
    auto box = p.Get<ReplyBox>(Reply);
    Message message;
    message.line = m_line;
    message.to = m_conversation->data.people;
    message.body = box->Text();
    message.attachments = box->Attachments();
    if (m_conversation->data.group)
    {
        message.conversation = m_id;
    }
    message.rcs = m_carrier->IsService();
    return message;
}

void
ChatPage::UpdateCompose()
{
    if (!m_conversation)
    {
        return;
    }
    auto box = p.Get<ReplyBox>(Reply);
    box->line = m_line;
    auto message = Compose();
    m_carrier->Update(message, true, m_conversation->data.group, Unanswered());
    message.rcs = box->chat = m_carrier->IsService();
    box->AllowChoice(m_carrier->HasChoice());
    if (message.body != m_typed)
    {
        m_typed = message.body;
        TellTyping(message.rcs && !m_typed.empty() && !m_sending && !m_loading);
    }
    box->SetStatus(ComposeStatus(message));
    box->AllowSend(!box->IsEmpty() && !m_sending && !message.to.empty() &&
                   (m_carrier->IsEmergency() || !box->IsBusy()));
}

Task<void>
ChatPage::Send()
{
    auto self = this;
    auto box = self->p.Get<ReplyBox>(Reply);
    if (!self->m_conversation || self->m_sending || box->IsEmpty() ||
        (box->IsBusy() && !self->m_carrier->IsEmergency()))
    {
        co_return;
    }
    auto message = self->Compose();
    self->m_sending = true;
    auto draft = self->m_draft;
    try
    {
        if (co_await CheckMessage(message) && co_await WarnGroup(message))
        {
            box->Clear();
            self->m_draft.clear();
            if (!draft.empty())
            {
                co_await Store().Delete(draft);
            }
            co_await SendAll(message);
        }
    }
    catch (Platform::Exception ^)
    {
        //
        // Nothing of it may be lost.
        //
        if (box->IsEmpty())
        {
            box->SetText(message.body);
            for (auto &attachment : message.attachments)
            {
                box->Add(attachment);
            }
        }
        Start(Ask(Messaging::Text(L"MessageErrorInfo_CantSendTitle"),
                  Messaging::Text(L"MessageSendError_InvalidOther"),
                  Messaging::Text(L"CloseButtonLabel"))
                  .then([](WUXC::ContentDialogResult) {}));
    }
    self->m_sending = false;
    self->m_carrier->Prefer(false);
    self->UpdateCompose();
    if (self->m_active)
    {
        box->FocusText();
    }
}

/*++

Routine Description:

    What was not sent stays in the conversation as a draft.

--*/

Task<void>
ChatPage::KeepDraft()
{
    auto self = this;
    auto box = self->p.Get<ReplyBox>(Reply);
    if (!self->m_conversation)
    {
        co_return;
    }
    auto message = self->Compose();
    if (box->IsEmpty())
    {
        if (!self->m_draft.empty())
        {
            auto draft = self->m_draft;
            self->m_draft.clear();
            co_await Store().Delete(draft);
        }
        co_return;
    }
    message.id = self->m_draft;
    message.status = ChatMessageStatus::Draft;
    message.time = Now();
    co_await Store().Save(message);
}

void
ChatPage::Command(MessageItem ^item,
                  wchar_t const *what)
{
    std::wstring name = what;
    if (name == L"Copy")
    {
        auto data = ref new Windows::ApplicationModel::DataTransfer::DataPackage();
        data->SetText(Str(item->BodyText()));
        Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(data);
    }
    else if (name == L"Forward")
    {
        Go().compose(Messaging::Forward({item}));
    }
    else if (name == L"Delete")
    {
        Start(DeleteMessages({item}));
    }
    else if (name == L"Details")
    {
        Go().details(item);
    }
    else if (name == L"Error")
    {
        ShowError(item->data);
    }
    else if (name == L"Action")
    {
        auto status = item->data.status;
        if (item->data.kind == MessageKind::File &&
            (status == ChatMessageStatus::Sending ||
             status == ChatMessageStatus::ReceiveDownloading))
        {
            Start(Store().Cancel(item->data.id).then([](bool) {}));
            return;
        }
        Start(item->data.incoming ? Store().Download(item->data.id) : Store().Retry(item->data.id));
    }
    else if (name == L"Decline")
    {
        Start(Store().Cancel(item->data.id).then([](bool) {}));
    }
}

Task<void>
ChatPage::DeleteMessages(std::vector<MessageItem ^> items)
{
    auto self = this;
    if (items.empty() ||
        co_await Ask(Messaging::Text(items.size() > 1 ? L"DeleteSelectedMessages_Title"
                                                      : L"DeleteMessage_Title"),
                     L"", Messaging::Text(L"DeleteMessage_DeleteButton"),
                     Messaging::Text(L"DeleteMessage_CancelButton")) !=
            WUXC::ContentDialogResult::Primary)
    {
        co_return;
    }
    self->Select(false);
    for (auto item : items)
    {
        co_await Store().Delete(item->data.id);
        unsigned at;
        if (self->m_messages->IndexOf(item, &at))
        {
            self->m_messages->RemoveAt(at);
        }
    }
}
} // namespace Views
} // namespace Microsoft::Apps::Messaging
