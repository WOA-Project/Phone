/*++

Module Name:

    Rules.cpp

Abstract:

    What Windows and the original app say about a message before and after it is sent.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Texts.h"
#include "Views.h"

using WAC::ChatMessageValidationStatus;
using Windows::Data::Json::JsonObject;
using Windows::Data::Json::JsonValue;
using Windows::UI::Popups::MessageDialog;
using Windows::UI::Popups::UICommand;

namespace Microsoft::Apps::Messaging
{
bool
IsMms(Message const &message)
{
    if (message.rcs)
    {
        return false;
    }
    if (!message.attachments.empty() || !message.subject.empty())
    {
        return true;
    }
    auto line = FindLine(message.line);
    return message.to.size() > 1 && line && line->mms;
}

/*++

Routine Description:

    The counter only appears when a text gets close to the end of its first part.

--*/

std::wstring
ComposeStatus(Message const &message)
{
    unsigned const closeToEnd = 20;
    if (message.to.empty() || (message.body.empty() && message.attachments.empty()))
    {
        return L"";
    }
    if (IsMms(message))
    {
        return Std(Text(L"ReplyBox_MmsIndicator"));
    }
    auto validation = Store().Validate(message);
    if (validation.status == ChatMessageValidationStatus::MessageTooLarge)
    {
        return Std(
            Text(message.rcs ? L"RcsCharCount_MessageTooLong" : L"SMSCharCount_MessageTooLong"));
    }
    auto used = static_cast<unsigned>(message.body.size());
    auto total = used + validation.left;
    if (validation.parts > 1)
    {
        return Format(
            L"SMSCharCount_MultipleMessagesFormat",
            {std::to_wstring(validation.parts), std::to_wstring(used), std::to_wstring(total)});
    }
    if (validation.parts == 1 && validation.left < closeToEnd)
    {
        return Format(message.rcs ? L"RCSCharCount_Format" : L"SMSCharCount_SingleMessageFormat",
                      {std::to_wstring(used), std::to_wstring(total)});
    }
    return L"";
}

Task<bool>
CheckMessage(Message message)
{
    auto validation = Store().Validate(message);
    auto text = L"";
    auto roaming = false;
    switch (validation.status)
    {
    case ChatMessageValidationStatus::Valid:
    case ChatMessageValidationStatus::ValidWithLargeMessage:
        co_return true;
    case ChatMessageValidationStatus::NoRecipients:
        text = L"MessageSendError_NoRecipients";
        break;
    case ChatMessageValidationStatus::MessageTooLarge:
        text = L"MessageSendError_MessageTooLarge";
        break;
    case ChatMessageValidationStatus::TooManyRecipients:
        text = L"MessageSendError_TooManyRecipients";
        break;
    case ChatMessageValidationStatus::TransportInactive:
        text = L"MessageSendError_TransportInactive";
        break;
    case ChatMessageValidationStatus::TransportNotFound:
        text = L"MessageSendError_TransportNotFound";
        break;
    case ChatMessageValidationStatus::TooManyAttachments:
        text = L"MessageSendError_TooManyAttachments";
        break;
    case ChatMessageValidationStatus::InvalidRecipients:
        text = L"MessageSendError_InvalidRecipients";
        break;
    case ChatMessageValidationStatus::InvalidBody:
        text = L"MessageSendError_InvalidBody";
        break;
    case ChatMessageValidationStatus::VoiceRoamingRestriction:
        text = L"MessageSendError_VoiceRoamingRestriction";
        roaming = true;
        break;
    case ChatMessageValidationStatus::DataRoamingRestriction:
        text = L"MessageSendError_DataRoamingRestriction";
        roaming = true;
        break;
    case ChatMessageValidationStatus::InvalidData:
        text = L"MessageSendError_InvalidData";
        break;
    default:
        text = L"MessageSendError_InvalidOther";
        break;
    }
    auto line = FindLine(message.line);
    auto shown = Str(Fill(Text(text), {std::to_wstring(line ? line->maxRecipients : 0)}));
    auto title = Text(L"MessageErrorInfo_CantSendTitle");
    if (!roaming)
    {
        co_await Ask(title, shown, Text(L"CloseButtonLabel"));
        co_return false;
    }
    auto answer = co_await Ask(
        title, shown, Text(L"MessageSendError_VoiceOrDataRoamingRestriction_SettingsButton"),
        Text(L"MessageSendError_VoiceOrDataRoamingRestriction_CancelButton"));
    if (answer == WUXC::ContentDialogResult::Primary)
    {
        Open(L"ms-settings:network-cellular");
    }
    co_return false;
}

/*++

Routine Description:

    A transport's entry in GroupTextWarningShown records that the user
    has seen the warning. The setting is a JSON object keyed by the
    original transport id.

--*/

static JsonObject ^
GroupWarnings()
{
    auto values = Windows::Storage::ApplicationData::Current->LocalSettings->Values;
    auto key = ref new String(GroupWarning::SettingKey);
    if (values->HasKey(key))
    {
        auto value = values->Lookup(key);

        //
        // Earlier builds of this port saved a single Boolean. It has no
        // transport id and cannot establish that this line was warned.
        //
        if (!dynamic_cast<Platform::IBox<bool> ^>(value))
        {
            auto saved = safe_cast<String ^>(value);
            if (saved && !saved->IsEmpty())
            {
                return JsonObject::Parse(saved);
            }
        }
    }

    return ref new JsonObject();
}

Task<bool>
WarnGroup(Message message)
{
    auto line = FindLine(message.line);
    if (!line || !GroupWarning::Applies(message.to.size(), line->groupWarningRequired))
    {
        co_return true;
    }

    auto warnings = GroupWarnings();
    auto id = Str(line->id);
    auto shown = warnings->GetNamedBoolean(id, false);
    auto strings = GroupWarning::DialogFor(message.to.size(), line->groupWarningRequired,
                                           shown, line->hasMultiLine);
    if (!strings)
    {
        co_return true;
    }

    //
    // Both compose and reply record the warning before opening the
    // platform dialog. Cancel leaves this transport's entry in place.
    //
    warnings->Insert(id, JsonValue::CreateBooleanValue(true));
    SetSetting(GroupWarning::SettingKey, warnings->Stringify());

    auto dialog = ref new MessageDialog(Text(strings->content), Text(strings->title));
    auto send = ref new UICommand(Text(strings->send));
    send->Id = ref new Platform::Box<int>(0);
    dialog->Commands->Append(send);

    auto cancel = ref new UICommand(Text(strings->cancel));
    cancel->Id = ref new Platform::Box<int>(1);
    dialog->Commands->Append(cancel);

    auto answer = co_await dialog->ShowAsync();
    co_return answer && safe_cast<Platform::IBox<int> ^>(answer->Id)->Value == 0;
}

void
ShowError(Message const &message)
{
    using WAC::ChatTransportErrorCodeCategory;
    using WAC::ChatTransportInterpretedErrorCode;
    auto text = Std(Text(message.incoming ? L"MessageErrorInfo_ExplanationIncoming"
                                          : L"MessageErrorInfo_ExplanationOutgoing"));
    auto add = [&](std::wstring const &line) { text += L"\n\n" + line; };
    switch (message.error)
    {
    case ChatTransportInterpretedErrorCode::InvalidRecipientAddress:
        add(Std(Text(L"MessageErrorInfo_InvalidPhoneNumber")));
        break;
    case ChatTransportInterpretedErrorCode::NetworkConnectivity:
        add(Std(Text(L"MessageErrorInfo_NetworkConnectivity")));
        break;
    case ChatTransportInterpretedErrorCode::ServiceDenied:
        add(Std(Text(L"MessageErrorInfo_ServiceDenied")));
        break;
    case ChatTransportInterpretedErrorCode::Timeout:
        add(Std(Text(L"MessageErrorInfo_Timeout")));
        break;
    }
    if (message.errorKind != ChatTransportErrorCodeCategory::None)
    {
        add(Format(L"MessageErrorInfo_ErrorCodeFormat",
                   {Std(Text(message.errorKind == ChatTransportErrorCodeCategory::Http
                                 ? L"MessageErrorInfo_ErrorTypeHttp"
                             : message.errorKind == ChatTransportErrorCodeCategory::MmsServer
                                 ? L"MessageErrorInfo_ErrorTypeMms"
                             : message.rcs ? L"MessageErrorInfo_ErrorTypeRcs"
                                           : L"MessageErrorInfo_ErrorTypeSms")),
                    std::to_wstring(message.errorCode)}));
    }
    Start(Ask(Text(message.incoming ? L"MessageErrorInfo_CantReceiveTitle"
                                    : L"MessageErrorInfo_CantSendTitle"),
              Str(text), Text(L"CloseButtonLabel"))
              .then([](WUXC::ContentDialogResult) {}));
}

/*++

Routine Description:

    The rules of the original (RcsPipe) for the chat service: it has to be there for everything in
    the message, and every phone has to take it. A phone that is off still gets it when the service
    keeps messages, but not when it already left one unanswered for too long.

--*/

Task<bool>
ServiceCarries(Message message,
               bool existing,
               bool group,
               bool ask)
{
    auto line = FindLine(message.line);
    if (!line || message.to.empty())
    {
        co_return false;
    }
    if (group)
    {
        co_return true; // it is a group of the service, SMS does not know it
    }
    auto service = line->service;
    auto files = !message.attachments.empty();
    if (!service.active || !service.chat || (files && !service.files))
    {
        co_return false;
    }
    if (message.to.size() > 1 && (existing || !service.groups))
    {
        co_return false; // a conversation that began as MMS stays that
    }
    for (auto &number : message.to)
    {
        auto phone = co_await Store().AbilitiesOf(message.line, number, ask);
        auto late = message.time && Now() - message.time > service.deliverySeconds * 10000000LL;
        if (!phone.chat || (files && !phone.files) || (late && !phone.integrated) ||
            (!phone.online && !(service.keepsChat && (!files || service.keepsFiles))))
        {
            co_return false;
        }
    }
    co_return true;
}

void
Views::Carrier::Update(Message const &message,
                       bool existing,
                       bool group,
                       long long unanswered)
{
    auto key = message.line + (group ? L"g" : L"") + (message.attachments.empty() ? L"" : L"f") +
               std::to_wstring(unanswered);
    for (auto &number : message.to)
    {
        key += L"," + number;
    }
    if (key == m_key)
    {
        return;
    }
    m_key = key;
    m_group = group;
    m_existing = existing;
    auto question = message;
    question.time = unanswered;
    m_emergency = false;
    ::Start(Decide(question, ++m_version));
    ::Start(LookForEmergency(message.to, m_version));
}

Task<void>
Views::Carrier::LookForEmergency(std::vector<std::wstring> people,
                                 int version)
{
    auto self = this;
    for (auto &number : people)
    {
        auto emergency = co_await Store().IsEmergency(number);
        if (version != self->m_version)
        {
            co_return;
        }
        if (emergency)
        {
            self->m_emergency = true;
            if (self->changed)
            {
                self->changed();
            }
            co_return;
        }
    }
}

void
Views::Carrier::Forget()
{
    m_key.clear();
}

Task<void>
Views::Carrier::Decide(Message message,
                       int version)
{
    auto self = this;
    for (auto ask : {false, true})
    {
        auto able = co_await ServiceCarries(message, self->m_existing, self->m_group, ask);
        if (version != self->m_version)
        {
            co_return;
        }
        if (able != self->m_able)
        {
            self->m_able = able;
            if (self->changed)
            {
                self->changed();
            }
        }
        auto line = FindLine(message.line);
        if (able || !line || !line->service.active)
        {
            co_return;
        }
    }
}

/*++

Routine Description:

    The chat service takes one text or one file at a time.

--*/

Task<std::wstring>
SendAll(Message message)
{
    if (!message.rcs || message.attachments.empty())
    {
        co_return co_await Store().Send(message);
    }
    auto files = std::move(message.attachments);
    message.attachments.clear();
    std::wstring conversation;
    if (!message.body.empty())
    {
        conversation = co_await Store().Send(message);
        message.body.clear();
    }
    message.kind = MessageKind::File;
    for (auto &file : files)
    {
        if (message.to.size() > 1 && message.conversation.empty())
        {
            message.conversation = conversation; // the first message made the group
        }
        message.attachments = {file};
        conversation = co_await Store().Send(message);
    }
    co_return conversation;
}

NewMessage
Forward(std::vector<MessageItem ^> const &items)
{
    NewMessage result;
    for (auto item : items)
    {
        auto text = item->BodyText();
        if (!text.empty())
        {
            result.body += (result.body.empty() ? L"" : L"\r\n") + text;
        }
        for (auto &attachment : item->data.attachments)
        {
            if (KindOf(attachment) != ContentKind::Text && attachment.data &&
                _wcsicmp(attachment.mime.c_str(), L"application/smil"))
            {
                result.attachments.push_back(attachment);
            }
        }
    }
    return result;
}
} // namespace Microsoft::Apps::Messaging
