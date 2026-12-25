/*++

Module Name:

    ComposePage.cpp

Abstract:

    A new message.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Texts.h"
#include "Views.h"

namespace Microsoft::Apps::Messaging
{
namespace Views
{
enum
{
    Reply = 3,
    BackButton = 4,
    Lines = 6,
    HeaderPart = 7,
};

ComposePage::ComposePage() : m_carrier(ref new Carrier())
{
    LOAD(L"ComposePage");
    m_box = p.Get<ReplyBox>(Reply);
    m_people = p.Get<People::ComposeHeader>(HeaderPart)->box;
    if (CurrentLines().size() > 1)
    {
        FindName(L"ComposeLineSwitcher");
        m_lines = p.Get<LineSwitcher>(Lines);
    }
    if (auto back = p.Get<WUXC::Button>(BackButton))
    {
        SetName(back, Messaging::Text(L"BackButtonLabel"));
        back->Click += Calls<ComposePage>(this, [](ComposePage ^) { Go().back(); });
    }
    Platform::WeakReference weak(this);
    auto update = [weak]
    {
        if (auto self = weak.Resolve<ComposePage>())
        {
            self->Update();
        }
    };
    m_box->changed = update;
    m_people->changed = update;
    m_carrier->changed = update;
    m_box->choose = [weak](bool sms)
    {
        if (auto self = weak.Resolve<ComposePage>())
        {
            self->m_carrier->Prefer(sms);
            self->Update();
        }
    };
    if (m_lines)
    {
        m_lines->changed = update;
    }
    m_box->send = [weak]
    {
        if (auto self = weak.Resolve<ComposePage>())
        {
            Start(self->Send());
        }
    };
    Loaded += Calls<ComposePage>(this,
                                 [](ComposePage ^self)
                                 {
                                     if (self->m_people->Numbers().empty())
                                     {
                                         self->m_people->FocusBox();
                                     }
                                     else
                                     {
                                         self->m_box->FocusText();
                                     }
                                 });
}

void
ComposePage::OnNavigatedTo(NavigationEventArgs ^args)
{
    auto request = dynamic_cast<ComposeRequest ^>(args->Parameter);
    if (m_lines)
    {
        m_lines->Fill(request ? request->message.line : L"");
    }
    if (request)
    {
        for (auto &number : request->message.to)
        {
            m_people->Add(number);
        }
        m_draft = request->message.draft;
        m_box->SetText(request->message.body);
        for (auto &attachment : request->message.attachments)
        {
            m_box->Add(attachment);
        }
        if (request->message.shared)
        {
            Start(m_box->AddShared(request->message.shared));
        }
    }
    Update();
}

void
ComposePage::OnNavigatedFrom(NavigationEventArgs ^)
{
    m_done = true;
}

Message
ComposePage::Compose()
{
    Message message;
    message.line = m_lines                  ? m_lines->Selected()
                   : CurrentLines().empty() ? L""
                                            : CurrentLines()[0].id;
    message.to = m_people->Numbers();
    message.body = m_box->Text();
    message.attachments = m_box->Attachments();
    message.rcs = m_carrier->IsService();
    return message;
}

void
ComposePage::Update()
{
    auto message = Compose();
    m_carrier->Update(message, false, false, 0);
    message.rcs = m_box->chat = m_carrier->IsService();
    m_box->AllowChoice(m_carrier->HasChoice());
    m_box->line = message.line;
    m_box->SetStatus(ComposeStatus(message));
    m_box->AllowSend(!m_box->IsEmpty() && !m_sending && !message.to.empty() &&
                     (m_carrier->IsEmergency() || (!m_box->IsBusy() && m_people->IsValid())));
}

Task<void>
ComposePage::Send()
{
    auto self = this;
    if (self->m_sending)
    {
        co_return;
    }
    auto message = self->Compose();
    self->m_sending = true;
    self->Update();
    auto failed = false;
    try
    {
        if (co_await CheckMessage(message) && co_await WarnGroup(message))
        {
            //
            // A group of the chat service begins with its first message. Asking for the
            // conversation before that makes one for MMS.
            //
            std::wstring conversation;
            if (message.rcs && message.to.size() > 1)
            {
                conversation = co_await SendAll(message);
            }
            else
            {
                conversation = co_await Store().ConversationOf(message);
                co_await SendAll(message);
            }
            if (!self->m_draft.empty())
            {
                co_await Store().Delete(self->m_draft);
            }
            self->m_done = true;
            if (conversation.empty())
            {
                Go().list();
            }
            else
            {
                Go().chat(conversation);
            }
        }
    }
    catch (Platform::Exception ^)
    {
        failed = true;
    }
    self->m_sending = false;
    self->Update();
    if (failed)
    {
        co_await Ask(Messaging::Text(L"MessageErrorInfo_CantSendTitle"),
                     Messaging::Text(L"MessageSendError_InvalidOther"),
                     Messaging::Text(L"CloseButtonLabel"));
    }
}

/*++

Routine Description:

    Asks what happens to a message that was not sent. Without a recipient there is no conversation
    that could keep it.

--*/

bool
ComposePage::GoBack()
{
    if (m_box->ClosePicker())
    {
        return true;
    }
    if (m_done || m_box->IsEmpty())
    {
        return false;
    }
    Start(Leave());
    return true;
}

Task<void>
ComposePage::Leave()
{
    auto self = this;
    auto message = self->Compose();
    auto answer = co_await Ask(Messaging::Text(L"DraftMessage_PromptTitle"), L"",
                               Messaging::Text(L"DraftMessage_PromptAccept"),
                               Messaging::Text(L"DraftMessage_PromptDecline"));
    if (answer == WUXC::ContentDialogResult::Primary)
    {
        message.id = self->m_draft;
        message.status = ChatMessageStatus::Draft;
        message.time = Now();
        try
        {
            co_await Store().Save(message);
        }
        catch (Platform::Exception ^)
        {
        }
    }
    else if (!self->m_draft.empty())
    {
        co_await Store().Delete(self->m_draft);
    }
    self->m_done = true;
    Go().back();
}
} // namespace Views
} // namespace Microsoft::Apps::Messaging
