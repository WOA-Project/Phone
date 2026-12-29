/*++

Module Name:

    Store.cpp

Abstract:

    The messages, lines and contacts of Windows.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Chat.h"
#include "Texts.h"

using Platform::Collections::Vector;
using WAC::ChatMessageManager;
using WAC::ChatMessageStore;
using Blocking =
    Windows::ApplicationModel::CommunicationBlocking::CommunicationBlockingAccessManager;
using namespace Windows::ApplicationModel::Contacts;
using namespace Windows::ApplicationModel::Calls;

namespace Microsoft::Apps::Messaging
{
/*++

Routine Description:

    Reads a property that is missing in some versions of Windows or can fail for some messages.

--*/

template <typename Call,
          typename Value>
static auto
Try(Call call,
    Value otherwise) -> decltype(call())
{
    try
    {
        return call();
    }
    catch (Platform::Exception ^)
    {
        return otherwise;
    }
}

template <typename Call>
static std::wstring
TryText(Call call)
{
    return Std(Try(call, static_cast<String ^>(nullptr)));
}

template <typename Call,
          typename Value>
static void
TryList(Call call,
        Value each)
{
    try
    {
        for (auto item : call())
        {
            each(item);
        }
    }
    catch (Platform::Exception ^)
    {
    }
}

/*++

Routine Description:

    The place of the SIM, from 0, that a transport of the messages belongs to. The phone service
    writes the ids like this.

--*/

static int
SlotOf(std::wstring const &transport)
{
    return transport == L"0" ? 0 : transport == L"10" ? 1 : -1;
}

static bool
IsTextLine(std::wstring const &id)
{
    if (SlotOf(id) >= 0)
    {
        return true;
    }

    auto count = WideCharToMultiByte(CP_UTF8, 0, id.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (!count)
    {
        return false;
    }

    std::string name(count, '\0');
    WideCharToMultiByte(CP_UTF8, 0, id.c_str(), -1, name.data(), count, nullptr, nullptr);
    return GroupWarning::InTextRange(name.c_str());
}

static MessageKind
KindOfMessage(WAC::ChatMessageKind kind)
{
    switch (kind)
    {
    case WAC::ChatMessageKind::FileTransferRequest:
        return MessageKind::File;
    case WAC::ChatMessageKind::JoinedConversation:
        return MessageKind::Joined;
    case WAC::ChatMessageKind::LeftConversation:
        return MessageKind::Left;
    case WAC::ChatMessageKind::OtherParticipantJoinedConversation:
        return MessageKind::OtherJoined;
    case WAC::ChatMessageKind::OtherParticipantLeftConversation:
        return MessageKind::OtherLeft;
    default:
        return MessageKind::Standard;
    }
}

static Message
ReadMessage(WAC::ChatMessage ^from)
{
    Message message;
    message.id = Std(from->Id);
    message.line = TryText([&] { return from->TransportId; });
    message.from = TryText([&] { return from->From; });
    message.body = TryText([&] { return from->Body; });
    message.subject = TryText([&] { return from->Subject; });
    message.time = Try([&] { return from->LocalTimestamp.UniversalTime; }, 0ll);
    message.status = Try([&] { return from->Status; }, ChatMessageStatus::Received);
    message.incoming = Try([&] { return from->IsIncoming; }, false);
    message.read = Try([&] { return from->IsRead; }, true);
    message.seen = Try([&] { return from->IsSeen; }, true);
    message.onSim = Try([&] { return from->IsSimMessage; }, false);
    message.automatic = Try([&] { return from->IsAutoReply; }, false);
    message.duringQuietHours = Try([&] { return from->IsReceivedDuringQuietHours; }, false);
    message.noReply = Try([&] { return from->IsReplyDisabled; }, false);
    message.noForward = Try([&] { return from->IsForwardingDisabled; }, false);
    message.quiet = Try([&] { return from->ShouldSuppressNotification; }, false);
    message.mms =
        Try([&] { return from->MessageOperatorKind == WAC::ChatMessageOperatorKind::Mms; }, false);
    TryList([&] { return from->Recipients; },
            [&](String ^recipient) { message.to.push_back(Std(recipient)); });
    TryList([&] { return from->RecipientSendStatuses; },
            [&](WFC::IKeyValuePair<String ^, ChatMessageStatus> ^status)
            { message.recipients[Std(status->Key)] = status->Value; });
    TryList([&] { return from->RecipientsDeliveryInfos; },
            [&](WAC::ChatRecipientDeliveryInfo ^info)
            {
                auto address = Std(info->TransportAddress);
                if (info->DeliveryTime)
                {
                    message.delivered.push_back(address);
                }
                if (info->ReadTime)
                {
                    message.readBy.push_back(address);
                }
                if (info->TransportErrorCodeCategory != WAC::ChatTransportErrorCodeCategory::None)
                {
                    message.errorKind = info->TransportErrorCodeCategory;
                    message.error = info->TransportInterpretedErrorCode;
                    message.errorCode = info->TransportErrorCode;
                }
            });
    TryList([&] { return from->Attachments; },
            [&](WAC::ChatMessageAttachment ^part)
            {
                Attachment attachment;
                attachment.mime = Std(part->MimeType);
                attachment.text = TryText([&] { return part->Text; });
                attachment.name = TryText([&] { return part->OriginalFileName; });
                attachment.data = Try([&] { return part->DataStreamReference; }, nullptr);
                attachment.thumbnail = Try([&] { return part->Thumbnail; }, nullptr);
                message.progress = Try([&] { return part->TransferProgress; }, 0.0);
                message.attachments.push_back(attachment);
            });
    message.rcs =
        Try([&] { return from->MessageOperatorKind == WAC::ChatMessageOperatorKind::Rcs; }, false);
    message.mms = !message.rcs && (message.mms || !message.attachments.empty());
    message.kind =
        KindOfMessage(Try([&] { return from->MessageKind; }, WAC::ChatMessageKind::Standard));
    message.downloadSize = Try([&] { return from->EstimatedDownloadSize; }, 0ull);
    message.conversation = TryText([&] { return from->ThreadingInfo->ConversationId; });
    return message;
}

static WAC::ChatMessage ^
MakeMessage(Message const &from)
{
    auto message = ref new WAC::ChatMessage();
    message->Body = Str(from.body);
    message->TransportId = Str(from.line);
    for (auto &number : from.to)
    {
        message->Recipients->Append(Str(number));
    }
    if (!from.subject.empty())
    {
        message->Subject = Str(from.subject);
    }
    for (auto &part : from.attachments)
    {
        auto attachment = ref new WAC::ChatMessageAttachment(Str(part.mime), part.data);
        if (!part.text.empty())
        {
            attachment->Text = Str(part.text);
        }
        if (!part.name.empty())
        {
            attachment->OriginalFileName = Str(part.name);
        }
        if (part.thumbnail)
        {
            attachment->Thumbnail = part.thumbnail;
        }
        message->Attachments->Append(attachment);
    }
    if (from.status == ChatMessageStatus::Draft)
    {
        message->Status = ChatMessageStatus::Draft;
    }
    if (from.rcs)
    {
        message->MessageOperatorKind = WAC::ChatMessageOperatorKind::Rcs;
        if (from.kind == MessageKind::File)
        {
            message->MessageKind = WAC::ChatMessageKind::FileTransferRequest;
        }
    }
    if (!from.conversation.empty())
    {
        auto info = ref new WAC::ChatConversationThreadingInfo();
        info->Kind = WAC::ChatConversationThreadingKind::ConversationId;
        info->ConversationId = Str(from.conversation);
        message->ThreadingInfo = info;
    }
    return message;
}

static void
ReadThreading(WAC::ChatConversation ^from,
              Conversation &conversation)
{
    if (auto info = Try([&] { return from->ThreadingInfo; }, nullptr))
    {
        using Kind = WAC::ChatConversationThreadingKind;
        auto kind = Try([&] { return info->Kind; }, Kind::Custom);
        conversation.threadedByParticipants = kind == Kind::Participants;
        conversation.group = kind == Kind::ConversationId;
        if (kind == Kind::ContactId)
        {
            conversation.contactId = TryText([&] { return info->ContactId; });
        }
    }
}

static Conversation
ReadConversation(WAC::ChatConversation ^from)
{
    Conversation conversation;
    conversation.id = Std(from->Id);
    conversation.subject = TryText([&] { return from->Subject; });
    conversation.latest = TryText([&] { return from->MostRecentMessageId; });
    conversation.unread = Try([&] { return from->HasUnreadMessages; }, false);
    conversation.muted = Try([&] { return from->IsConversationMuted; }, false);
    ReadThreading(from, conversation);

    TryList([&] { return from->Participants; },
            [&](String ^person) { conversation.people.push_back(Std(person)); });
    return conversation;
}

static String ^
ContactLabel(ContactPhoneKind kind)
{
    switch (kind)
    {
    case ContactPhoneKind::Mobile:
        return PeopleText(L"ContactPhoneDescriptionMobile");
    case ContactPhoneKind::Work:
        return PeopleText(L"ContactPhoneDescriptionWork");
    case ContactPhoneKind::Pager:
        return PeopleText(L"ContactPhoneDescriptionPager");
    case ContactPhoneKind::BusinessFax:
        return PeopleText(L"ContactPhoneDescriptionBusinessFax");
    case ContactPhoneKind::HomeFax:
        return PeopleText(L"ContactPhoneDescriptionHomeFax");
    case ContactPhoneKind::Company:
        return PeopleText(L"ContactPhoneDescriptionCompany");
    case ContactPhoneKind::Assistant:
        return PeopleText(L"ContactPhoneDescriptionAssistant");
    case ContactPhoneKind::Radio:
        return PeopleText(L"ContactPhoneDescriptionRadio");
    default:
        return PeopleText(L"ContactPhoneDescriptionHome");
    }
}

static Person
ReadPerson(Contact ^contact)
{
    Person person;
    person.contact = contact;
    person.name = TryText([&] { return contact->DisplayName; });
    TryList([&] { return contact->Phones; },
            [&](ContactPhone ^phone)
            {
                Number number;
                number.number = Std(phone->Number);
                number.label = TryText(
                    [&]
                    {
                        return phone->Description->IsEmpty() ? ContactLabel(phone->Kind)
                                                             : phone->Description;
                    });
                person.numbers.push_back(number);
            });
    return person;
}

//
// Before Windows 10 1903 the chat service was the same for all lines and did not tell when it came
// or went.
//
static bool
KnowsServiceOfLine()
{
    return Windows::Foundation::Metadata::ApiInformation::IsApiContractPresent(
        L"Windows.Foundation.UniversalApiContract", 7);
}

class WindowsStore final : public IStore
{
  public:
    Task<bool>
    Open() override
    {
        {
            std::lock_guard<std::mutex> hold(m_guard);
            if (m_store)
            {
                co_return true;
            }
        }
        auto store = co_await ChatMessageManager::RequestStoreAsync();
        if (!store)
        {
            co_return false;
        }

        UseStores(store, nullptr);
        co_return true;
    }

    void
    UseStores(ChatMessageStore ^messages,
              ContactStore ^contacts) override
    {
        {
            std::lock_guard<std::mutex> hold(m_guard);
            if (contacts)
            {
                m_contacts = contacts;
            }

            if (m_store)
            {
                return;
            }
            m_store = messages;
        }

        messages->StoreChanged +=
            ref new WF::TypedEventHandler<ChatMessageStore ^,
                                          WAC::ChatMessageStoreChangedEventArgs ^>(
                [this](ChatMessageStore ^, WAC::ChatMessageStoreChangedEventArgs ^args)
                { OnChanged(args); });
    }

    Task<std::vector<Line>>
    Lines() override
    {
        std::vector<Line> lines;
        std::vector<std::wstring> textIds;
        std::vector<std::wstring> rcsIds;

        auto transports = co_await ChatMessageManager::GetTransportsAsync();
        for (auto transport : transports)
        {
            if (transport->TransportKind != WAC::ChatMessageTransportKind::Text)
            {
                continue;
            }
            Line line;
            line.id = Std(transport->TransportId);
            line.name = Std(transport->TransportFriendlyName);
            line.active = transport->IsActive;
            line.slot = SlotOf(line.id) + 1;

            //
            // Count the manager's text lines before choosing which SIMs
            // are visible. An inactive line can still affect the warning.
            //
            if (IsTextLine(line.id))
            {
                textIds.push_back(line.id);
            }

            if (auto limits = Try([&] { return transport->Configuration; }, nullptr))
            {
                line.mms = limits->MaxAttachmentCount > 0;
                line.maxAttachments = limits->MaxAttachmentCount;
                line.maxRecipients = limits->MaxRecipientCount;
                line.maxKilobytes = limits->MaxMessageSizeInKilobytes;

                auto properties = limits->ExtendedProperties;
                auto key = ref new String(GroupWarning::ConfigurationKey);
                if (properties && properties->HasKey(key))
                {
                    auto value = safe_cast<WF::IPropertyValue ^>(properties->Lookup(key));
                    line.groupWarningRequired = value->GetBoolean();
                }
            }

            lines.push_back(line);
        }

        //
        // A phone lists the slot without a SIM too.
        //
        if (lines.size() > 1)
        {
            std::vector<Line> usable;
            for (auto &line : lines)
            {
                if (line.active)
                {
                    usable.push_back(line);
                }
            }
            if (!usable.empty())
            {
                lines = usable;
            }
        }
        try
        {
            lines = co_await AddPhoneLines(lines);
        }
        catch (Platform::Exception ^)
        {
        } // no phone: the names of the transports have to do
        try
        {
            co_await AddServices(rcsIds);
        }
        catch (Platform::Exception ^)
        {
        } // without the chat service everything goes as SMS and MMS
        auto multiple = GroupWarning::HasMultiLine(std::move(textIds), rcsIds);
        for (auto &line : lines)
        {
            line.hasMultiLine = multiple;

            auto service = m_services.find(line.id);
            if (service != m_services.end())
            {
                line.service = ReadService(service->second);
            }
        }
        co_return lines;
    }

    Task<std::vector<Conversation>>
    Conversations() override
    {
        std::vector<Conversation> result;
        auto reader = m_store->GetConversationReader();
        for (;;)
        {
            auto batch = co_await reader->ReadBatchAsync();
            if (!batch || !batch->Size)
            {
                break;
            }
            for (auto conversation : batch)
            {
                result.push_back(ReadConversation(conversation));
            }
        }
        co_return result;
    }

    Task<std::vector<Conversation>>
    GetConversation(std::wstring id) override
    {
        std::vector<Conversation> result;
        if (auto found = co_await FindConversation(id))
        {
            result.push_back(ReadConversation(found));
        }
        co_return result;
    }

    /*++

    Routine Description:

        Ask the store for the existing conversation keyed by this contact.
        As for participants, the lookup is independent of the inbox SIM filter.

    --*/

    Task<std::wstring>
    FindContactThread(std::wstring contactId) override
    {
        if (contactId.empty())
        {
            co_return std::wstring();
        }

        auto info = ref new WAC::ChatConversationThreadingInfo();
        info->Kind = WAC::ChatConversationThreadingKind::ContactId;
        info->ContactId = Str(contactId);

        auto found = co_await m_store->GetConversationFromThreadingInfoAsync(info);
        co_return found ? Std(found->Id) : std::wstring();
    }

    /*++

    Routine Description:

        A reader only goes on from where it is, so the last one of a conversation is kept for the
        older messages.

    --*/

    Task<std::vector<Message>>
    Messages(std::wstring conversation,
             std::wstring after,
             unsigned count) override
    {
        std::vector<Message> result;
        WAC::ChatMessageReader ^reader;
        auto skipping = false;
        if (!after.empty())
        {
            std::lock_guard<std::mutex> hold(m_guard);
            if (m_reader && m_readerConversation == conversation && m_readerLast == after)
            {
                reader = m_reader;
            }
        }
        if (!reader)
        {
            auto from = co_await FindConversation(conversation);
            if (!from)
            {
                co_return result;
            }
            reader = from->GetMessageReader();
            skipping = !after.empty();
        }
        while (result.size() < count)
        {
            auto batch = co_await reader->ReadBatchAsync(count);
            if (!batch || !batch->Size)
            {
                break;
            }
            for (auto message : batch)
            {
                if (skipping)
                {
                    skipping = Std(message->Id) != after;
                    continue;
                }
                result.push_back(ReadMessage(message));
            }
        }
        if (!result.empty())
        {
            std::lock_guard<std::mutex> hold(m_guard);
            m_reader = reader;
            m_readerConversation = conversation;
            m_readerLast = result.back().id;
        }
        co_return result;
    }

    Task<std::vector<Message>>
    GetMessage(std::wstring id) override
    {
        std::vector<Message> result;
        if (!id.empty())
        {
            try
            {
                if (auto found = co_await m_store->GetMessageAsync(Str(id)))
                {
                    result.push_back(ReadMessage(found));
                }
            }
            catch (Platform::Exception ^)
            {
            } // deleted a moment ago
        }
        co_return result;
    }

    Task<std::vector<Message>>
    Search(std::wstring text,
           unsigned count) override
    {
        std::vector<Message> result;
        auto options = ref new WAC::ChatQueryOptions();
        options->SearchString = Str(text);
        auto reader = m_store->GetSearchReader(options);
        while (result.size() < count)
        {
            auto batch = co_await reader->ReadBatchAsync();
            if (!batch || !batch->Size)
            {
                break;
            }
            for (auto item : batch)
            {
                if (item->ItemKind == WAC::ChatItemKind::Message)
                {
                    result.push_back(ReadMessage(safe_cast<WAC::ChatMessage ^>(item)));
                }
            }
        }
        co_return result;
    }

    Task<std::wstring>
    ConversationOf(Message message) override
    {
        if (!message.conversation.empty())
        {
            co_return message.conversation;
        }
        auto info = ref new WAC::ChatConversationThreadingInfo();
        info->Kind = WAC::ChatConversationThreadingKind::Participants;
        if (message.incoming && !message.from.empty())
        {
            info->Participants->Append(Str(message.from));
        }
        for (auto &number : message.to)
        {
            if (!message.incoming)
            {
                info->Participants->Append(Str(number));
            }
        }
        auto found = co_await m_store->GetConversationFromThreadingInfoAsync(info);
        co_return found ? Std(found->Id) : std::wstring();
    }

    Task<std::wstring>
    Send(Message message) override
    {
        message.status = ChatMessageStatus::Sending;
        auto sent = MakeMessage(message);
        co_await m_store->SendMessageAsync(sent);
        co_return ReadMessage(sent).conversation;
    }

    /*++

    Routine Description:

        A draft that is saved again takes the place of the old one.

    --*/

    Task<void>
    Save(Message message) override
    {
        message.status = ChatMessageStatus::Draft;
        co_await m_store->SaveMessageAsync(MakeMessage(message));
        if (!message.id.empty())
        {
            co_await Delete(message.id);
        }
    }

    Task<void>
    Retry(std::wstring id) override
    {
        co_await m_store->RetrySendMessageAsync(Str(id));
    }

    Task<void>
    Download(std::wstring id) override
    {
        co_await m_store->DownloadMessageAsync(Str(id));
    }

    Task<void>
    Delete(std::wstring id) override
    {
        co_await m_store->DeleteMessageAsync(Str(id));
    }

    Task<void>
    DeleteConversation(std::wstring id) override
    {
        if (auto found = co_await FindConversation(id))
        {
            co_await found->DeleteAsync();
        }
    }

    Task<void>
    MarkRead(std::wstring conversation) override
    {
        auto found = co_await FindConversation(conversation);
        if (found && found->HasUnreadMessages)
        {
            co_await found->MarkMessagesAsReadAsync();
        }
    }

    Task<void>
    Mute(std::wstring conversation,
         bool mute) override
    {
        if (auto found = co_await FindConversation(conversation))
        {
            found->IsConversationMuted = mute;
            co_await found->SaveAsync();
        }
    }

    Task<unsigned>
    Unseen(std::wstring line) override
    {
        auto lines = ref new Platform::Collections::Vector<String ^>();
        if (!line.empty())
        {
            lines->Append(Str(line));
        }
        auto count = lines->Size ? co_await m_store->GetUnseenCountAsync(lines)
                                 : co_await m_store->GetUnseenCountAsync();
        co_return static_cast<unsigned>((std::max)(count, 0));
    }

    Task<void>
    MarkSeen() override
    {
        co_await m_store->MarkAsSeenAsync();
    }

    Validation
    Validate(Message const &message) override
    {
        Validation result;
        try
        {
            auto answer = m_store->ValidateMessage(MakeMessage(message));
            result.status = answer->Status;
            result.parts = answer->PartCount ? answer->PartCount->Value : 0;
            result.maxParts = answer->MaxPartCount ? answer->MaxPartCount->Value : 0;
            result.left = answer->RemainingCharacterCountInPart
                              ? answer->RemainingCharacterCountInPart->Value
                              : 0;
        }
        catch (Platform::Exception ^)
        {
            result.status = WAC::ChatMessageValidationStatus::InvalidData;
        }
        return result;
    }

    Task<Person>
    Find(std::wstring number) override
    {
        Person none;
        try
        {
            auto store = co_await Contacts();
            if (!store || !IsNumber(number))
            {
                co_return none;
            }
            auto options =
                ref new ContactQueryOptions(Str(number), ContactQuerySearchFields::Phone);
            auto found = co_await store->GetContactReader(options)->ReadBatchAsync();
            if (found->Contacts->Size)
            {
                co_return ReadPerson(found->Contacts->GetAt(0));
            }
        }
        catch (Platform::Exception ^)
        {
        }
        co_return none;
    }

    /*++

    Routine Description:

        After a miss on a single protocol address, the phone queries the
        text as supplied. The contact reader determines the first match.
        Other callers of Find still use the phone number field only.

    --*/

    Task<Person>
    FindByAddress(std::wstring address) override
    {
        Person result;
        if (address.empty())
        {
            co_return result;
        }

        if (auto store = co_await Contacts())
        {
            auto options = ref new ContactQueryOptions(Str(address));
            auto found = co_await store->GetContactReader(options)->ReadBatchAsync();
            if (found && found->Contacts && found->Contacts->Size)
            {
                result.contact = found->Contacts->GetAt(0);
            }
        }

        co_return result;
    }

    Task<Person>
    FindById(std::wstring id) override
    {
        Person none;
        try
        {
            if (auto store = co_await Contacts())
            {
                if (auto contact = co_await store->GetContactAsync(Str(id)))
                {
                    co_return ReadPerson(contact);
                }
            }
        }
        catch (Platform::Exception ^)
        {
        }
        co_return none;
    }

    Task<std::vector<Person>>
    Suggest(std::wstring text) override
    {
        std::vector<Person> result;
        try
        {
            if (auto store = co_await Contacts())
            {
                auto found = co_await store->FindContactsAsync(Str(text));
                for (auto contact : found)
                {
                    auto person = ReadPerson(contact);
                    if (!person.numbers.empty())
                    {
                        result.push_back(person);
                    }
                }
            }
        }
        catch (Platform::Exception ^)
        {
        }
        co_return result;
    }

    Task<std::vector<Person>>
    Pick() override
    {
        std::vector<Person> result;
        auto picker = ref new ContactPicker();
        picker->DesiredFieldsWithContactFieldType->Append(ContactFieldType::PhoneNumber);
        if (auto contact = co_await picker->PickContactAsync())
        {
            result.push_back(ReadPerson(contact));
        }
        co_return result;
    }

    bool
    CanBlock() override
    {
        return Try([] { return Blocking::IsBlockingActive; }, false);
    }

    bool
    ShowBlockedMessages() override
    {
        return CanBlock() && Try(
                                 []
                                 {
                                     Blocking::ShowBlockedMessagesUI();
                                     return true;
                                 },
                                 false);
    }

    Task<BlockState>
    BlockingState(std::wstring number) override
    {
        if (!IsNumber(number) || !CanBlock())
        {
            co_return BlockState::Unknown;
        }
        try
        {
            auto blocked = co_await Blocking::IsBlockedNumberAsync(Str(number));
            if (CanBlock())
            {
                co_return blocked ? BlockState::Blocked : BlockState::Unblocked;
            }
        }
        catch (Platform::Exception ^)
        {
        }
        co_return BlockState::Unknown;
    }

    Task<bool>
    Block(std::wstring number,
          bool block) override
    {
        if (!IsNumber(number) || !CanBlock())
        {
            co_return false;
        }
        auto numbers = ref new Vector<String ^>();
        numbers->Append(Str(number));
        co_return block ? Blocking::ShowBlockNumbersUI(numbers)
                        : Blocking::ShowUnblockNumbersUI(numbers);
    }

    /*++

    Routine Description:

        The operator knows whether a phone can take a video call. Without an answer it cannot.

    --*/

    Task<bool>
    CanSee(std::wstring line,
           std::wstring number) override
    {
        auto phone = m_phones.find(line);
        if (phone == m_phones.end() || number.empty())
        {
            co_return false;
        }
        try
        {
            auto able =
                co_await PhoneCallVideoCapabilitiesManager::GetCapabilitiesAsync(Str(number));
            co_return able && able->IsVideoCallingCapable;
        }
        catch (Platform::Exception ^)
        {
        }
        co_return false;
    }

    Task<bool>
    Call(std::wstring line,
         std::wstring number,
         bool video) override
    {
        auto phone = m_phones.find(line);
        if (phone == m_phones.end())
        {
            co_return false;
        }
        auto options = ref new PhoneDialOptions();
        options->Number = Str(number);
        options->Media = video ? PhoneCallMedia::AudioAndVideo : PhoneCallMedia::Audio;
        try
        {
            phone->second->DialWithOptions(options);
        }
        catch (Platform::Exception ^)
        {
            co_return false;
        }
        co_return true;
    }

    /*++

    Routine Description:

        A phone that was asked before answers from what is known. The network takes a moment.

    --*/

    Task<Abilities>
    AbilitiesOf(std::wstring line,
                std::wstring number,
                bool ask) override
    {
        using WAC::ChatCapabilitiesManager;
        Abilities result;
        try
        {
            WAC::ChatCapabilities ^found;
            if (KnowsServiceOfLine())
            {
                found = ask ? co_await ChatCapabilitiesManager::GetCapabilitiesFromNetworkAsync(
                                  Str(number), Str(line))
                            : co_await ChatCapabilitiesManager::GetCachedCapabilitiesAsync(
                                  Str(number), Str(line));
            }
            else
            {
                found =
                    ask ? co_await ChatCapabilitiesManager::GetCapabilitiesFromNetworkAsync(
                              Str(number))
                        : co_await ChatCapabilitiesManager::GetCachedCapabilitiesAsync(Str(number));
            }
            if (found)
            {
                result.chat = found->IsChatCapable;
                result.files = found->IsFileTransferCapable;
                result.online = found->IsOnline;
                result.integrated = found->IsIntegratedMessagingCapable;
            }
        }
        catch (Platform::Exception ^)
        {
        } // nobody knows
        co_return result;
    }

    Task<void>
    Watch(std::wstring conversation) override
    {
        {
            std::lock_guard<std::mutex> hold(m_guard);
            if (m_watched)
            {
                m_watched->RemoteParticipantComposingChanged -= m_watching;
                m_watched = nullptr;
            }
            m_typing.clear();
        }
        if (conversation.empty() || m_services.empty())
        {
            co_return;
        }
        auto found = co_await FindConversation(conversation);
        if (!found)
        {
            co_return;
        }
        std::lock_guard<std::mutex> hold(m_guard);
        m_watched = found;
        m_watching = found->RemoteParticipantComposingChanged +=
            ref new WF::TypedEventHandler<WAC::ChatConversation ^,
                                          WAC::RemoteParticipantComposingChangedEventArgs ^>(
                [this, conversation](WAC::ChatConversation ^,
                                     WAC::RemoteParticipantComposingChangedEventArgs ^args)
                {
                    {
                        std::lock_guard<std::mutex> hold(m_guard);
                        auto who = Std(args->ParticipantAddress);
                        m_typing.erase(std::remove(m_typing.begin(), m_typing.end(), who),
                                       m_typing.end());
                        if (args->IsComposing)
                        {
                            m_typing.push_back(who);
                        }
                    }
                    Tell(Change::Typing, conversation);
                });
    }

    std::vector<std::wstring>
    Typing() override
    {
        std::lock_guard<std::mutex> hold(m_guard);
        return m_typing;
    }

    Task<void>
    TellTyping(std::wstring line,
               std::wstring number,
               bool typing) override
    {
        WAC::ChatConversation ^conversation;
        {
            std::lock_guard<std::mutex> hold(m_guard);
            conversation = m_watched;
        }
        if (conversation)
        {
            conversation->NotifyLocalParticipantComposing(Str(line), Str(number), typing);
        }
        co_return;
    }

    Task<void>
    LeaveGroup(std::wstring conversation) override
    {
        if (auto found = co_await FindConversation(conversation))
        {
            co_await WAC::RcsManager::LeaveConversationAsync(found);
        }
    }

    Task<bool>
    Cancel(std::wstring id) override
    {
        auto message = co_await m_store->GetMessageAsync(Str(id));
        if (!message)
        {
            co_return false;
        }
        co_return message->IsIncoming ? co_await m_store->TryCancelDownloadMessageAsync(Str(id))
                                      : co_await m_store->TryCancelSendMessageAsync(Str(id));
    }

    std::vector<ServiceNotice>
    TakeNotices() override
    {
        std::lock_guard<std::mutex> hold(m_guard);
        return std::move(m_notices);
    }

    Task<bool>
    BecomeDefault(bool text) override
    {
        auto transports = co_await ChatMessageManager::GetTransportsAsync();
        for (auto transport : transports)
        {
            if (!text || transport->TransportKind == WAC::ChatMessageTransportKind::Text)
            {
                co_await transport->RequestSetAsNotificationProviderAsync();
                co_return true;
            }
        }
        co_return false;
    }

    Task<bool>
    IsEmergency(std::wstring number) override
    {
        auto calls = co_await Calls();
        co_return calls &&co_await calls->IsEmergencyPhoneNumberAsync(Str(number));
    }

    /*++

    Routine Description:

        The messages of Skype had a transport of the kind Custom.

    --*/

    Task<void>
    DeletePrivateMessages() override
    {
        auto store = co_await ChatMessageManager::RequestStoreAsync();
        if (!store)
        {
            throw ref new Platform::AccessDeniedException();
        }
        auto transports = co_await ChatMessageManager::GetTransportsAsync();
        for (auto transport : transports)
        {
            if (transport->TransportKind != WAC::ChatMessageTransportKind::Custom)
            {
                continue;
            }
            auto ids = ref new Vector<String ^>();
            ids->Append(transport->TransportId);
            auto reader = store->GetConversationReader(ids);
            auto conversations = co_await reader->ReadBatchAsync(INT_MAX);
            for (auto conversation : conversations)
            {
                co_await conversation->DeleteAsync();
            }
        }
    }

    Task<void>
    DeleteOwnCalls() override
    {
        auto store = co_await PhoneCallHistoryManager::RequestStoreAsync(
            PhoneCallHistoryStoreAccessType::AppEntriesReadWrite);
        if (!store)
        {
            throw ref new Platform::AccessDeniedException();
        }
        auto reader = store->GetEntryReader();
        for (;;)
        {
            auto entries = co_await reader->ReadBatchAsync();
            if (!entries->Size)
            {
                break;
            }
            co_await store->DeleteEntriesAsync(entries);
        }
    }

    Task<void>
    DeleteOwnContacts() override
    {
        auto store = co_await ContactManager::RequestStoreAsync(
            ContactStoreAccessType::AppContactsReadWrite);
        auto notes = co_await ContactManager::RequestAnnotationStoreAsync(
            ContactAnnotationStoreAccessType::AppAnnotationsReadWrite);
        if (!store || !notes)
        {
            throw ref new Platform::AccessDeniedException();
        }
        auto lists = co_await store->FindContactListsAsync();
        for (auto list : lists)
        {
            co_await list->DeleteAsync();
        }
        auto annotations = co_await notes->FindAnnotationListsAsync();
        for (auto list : annotations)
        {
            co_await list->DeleteAsync();
        }
    }

  private:
    std::mutex m_guard;
    ChatMessageStore ^m_store;
    ContactStore ^m_contacts;
    WAC::ChatMessageReader ^m_reader;
    std::wstring m_readerConversation;
    std::wstring m_readerLast;
    PhoneCallStore ^m_calls;
    std::map<std::wstring, PhoneLine ^> m_phones; // by the id of the transport
    std::map<std::wstring, WAC::RcsTransport ^> m_services;
    WAC::RcsEndUserMessageManager ^m_operator;
    std::vector<ServiceNotice> m_notices;
    WAC::ChatConversation ^m_watched;
    Windows::Foundation::EventRegistrationToken m_watching{};
    std::vector<std::wstring> m_typing;
    bool m_listening = false; // to changes of the chat service

    static unsigned
    Extended(WAC::RcsTransport ^transport,
             wchar_t const *name,
             unsigned otherwise)
    {
        return Try(
            [&]
            {
                auto key = ref new String(name);
                auto all = transport->ExtendedProperties;
                if (!all->HasKey(key))
                {
                    return otherwise;
                }
                auto value = safe_cast<WF::IPropertyValue ^>(all->Lookup(key));
                return value->Type == WF::PropertyType::Boolean
                           ? static_cast<unsigned>(value->GetBoolean())
                           : static_cast<unsigned>(value->GetUInt32());
            },
            otherwise);
    }

    /*++

    Routine Description:

        The names of the properties and what is used without them are those of the original app.

    --*/

    static ChatService
    ReadService(WAC::RcsTransport ^transport)
    {
        using WAC::RcsServiceKind;
        unsigned const missing = 3; // the states of a number the service cannot use
        unsigned const wrong = 4;
        ChatService service;
        auto can = [&](RcsServiceKind kind)
        { return Try([&] { return transport->IsServiceKindSupported(kind); }, false); };
        auto keeps = [&](RcsServiceKind kind)
        { return Try([&] { return transport->IsStoreAndForwardEnabled(kind); }, false); };
        auto number = Extended(transport, L"IdentityState", 0);
        service.needsNumber = number == missing || number == wrong;
        service.active = Try([&] { return transport->IsActive; }, false) &&
                         Extended(transport, L"IsRCSEnabled", 1) != 0;
        service.chat = can(RcsServiceKind::Chat);
        service.groups = can(RcsServiceKind::GroupChat);
        service.files = can(RcsServiceKind::FileTransfer);
        service.keepsChat = keeps(RcsServiceKind::Chat);
        service.keepsFiles = keeps(RcsServiceKind::FileTransfer);
        service.deliverySeconds =
            Extended(transport, L"ChatDeliveryTimeout", service.deliverySeconds);
        service.composingSeconds =
            Extended(transport, L"ChatComposingEventTimeout", service.composingSeconds);
        if (auto limits = Try([&] { return transport->Configuration; }, nullptr))
        {
            service.maxFileKilobytes = (std::max)(limits->MaxFileSizeInKilobytes, 0);
            service.maxRecipients = (std::max)(limits->MaxRecipientCount, 0);
        }
        return service;
    }

    /*++

    Routine Description:

        The chat service of a SIM has the same id as its transport for SMS.

    --*/

    Task<void>
    AddServices(std::vector<std::wstring> &ids)
    {
        auto found = co_await WAC::RcsManager::GetTransportsAsync();
        std::map<std::wstring, WAC::RcsTransport ^> services;
        for (auto transport : found)
        {
            auto id = Std(transport->TransportId);
            ids.push_back(id);

            auto known = m_services.find(id);
            services[id] = known == m_services.end() ? transport : known->second;
            if (known == m_services.end())
            {
                transport->ServiceKindSupportedChanged +=
                    ref new WF::TypedEventHandler<WAC::RcsTransport ^,
                                                  WAC::RcsServiceKindSupportedChangedEventArgs ^>(
                        [this](WAC::RcsTransport ^, WAC::RcsServiceKindSupportedChangedEventArgs ^)
                        { Tell(Change::Lines, L""); });
            }
        }
        m_services = std::move(services);
        if (!m_listening && KnowsServiceOfLine())
        {
            m_listening = true;
            WAC::RcsManager::TransportListChanged += ref new WF::EventHandler<Object ^>(
                [this](Object ^, Object ^) { Tell(Change::Lines, L""); });
        }
        if (!m_operator && !m_services.empty())
        {
            m_operator = WAC::RcsManager::GetEndUserMessageManager();
            m_operator->MessageAvailableChanged +=
                ref new WF::TypedEventHandler<WAC::RcsEndUserMessageManager ^,
                                              WAC::RcsEndUserMessageAvailableEventArgs ^>(
                    [this](WAC::RcsEndUserMessageManager ^,
                           WAC::RcsEndUserMessageAvailableEventArgs ^args) { OnNotice(args); });
        }
    }

    void
    OnNotice(WAC::RcsEndUserMessageAvailableEventArgs ^args)
    {
        auto message = args->IsMessageAvailable ? args->Message : nullptr;
        if (!message)
        {
            return;
        }
        ServiceNotice notice;
        notice.line = TryText([&] { return message->TransportId; });
        notice.title = TryText([&] { return message->Title; });
        notice.text = TryText([&] { return message->Text; });
        TryList([&] { return message->Actions; }, [&](WAC::RcsEndUserMessageAction ^action)
                { notice.answers.push_back(Std(action->Label)); });
        notice.reply = [message](unsigned which) -> Task<void>
        { return Task<void>(message->SendResponseAsync(message->Actions->GetAt(which))); };
        {
            std::lock_guard<std::mutex> hold(m_guard);
            m_notices.push_back(notice);
        }
        Tell(Change::Notice, L"");
    }

    void
    OnChanged(WAC::ChatMessageStoreChangedEventArgs ^args)
    {
        auto id = args->Id ? Std(args->Id) : std::wstring();
        switch (args->Kind)
        {
        case WAC::ChatStoreChangedEventKind::MessageCreated:
        case WAC::ChatStoreChangedEventKind::MessageModified:
            Tell(Change::Message, id);
            break;
        case WAC::ChatStoreChangedEventKind::MessageDeleted:
            Tell(Change::MessageGone, id);
            break;
        case WAC::ChatStoreChangedEventKind::ConversationModified:
            Tell(Change::Conversation, id);
            break;
        case WAC::ChatStoreChangedEventKind::ConversationDeleted:
            Tell(Change::ConversationGone, id);
            break;
        case WAC::ChatStoreChangedEventKind::ConversationTransportDeleted:
            Tell(Change::Lines, id);
            break;
        default:
            Tell(Change::All, id);
        }
    }

    Task<WAC::ChatConversation ^>
    FindConversation(std::wstring id)
    {
        try
        {
            co_return co_await m_store->GetConversationAsync(Str(id));
        }
        catch (Platform::Exception ^)
        {
        }
        co_return nullptr;
    }

    Task<PhoneCallStore ^>
    Calls()
    {
        if (!m_calls)
        {
            m_calls = co_await PhoneCallManager::RequestStoreAsync();
        }
        co_return m_calls;
    }

    Task<ContactStore ^>
    Contacts()
    {
        {
            std::lock_guard<std::mutex> hold(m_guard);
            if (m_contacts)
            {
                co_return m_contacts;
            }
        }

        auto contacts = co_await ContactManager::RequestStoreAsync(
            ContactStoreAccessType::AllContactsReadOnly);

        std::lock_guard<std::mutex> hold(m_guard);
        if (!m_contacts)
        {
            m_contacts = contacts;
        }
        co_return m_contacts;
    }

    /*++

    Routine Description:

        Names, colours and the order of the SIMs come from the lines of the phone.

    --*/

    Task<std::vector<Line>>
    AddPhoneLines(std::vector<Line> lines)
    {
        auto watcher = (co_await Calls())->RequestLineWatcher();
        auto ids = std::make_shared<std::vector<Platform::Guid>>();
        concurrency::task_completion_event<void> done;
        watcher->LineAdded +=
            ref new WF::TypedEventHandler<PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^>(
                [ids](PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^args)
                { ids->push_back(args->LineId); });
        watcher->EnumerationCompleted +=
            ref new WF::TypedEventHandler<PhoneLineWatcher ^, Object ^>(
                [done](PhoneLineWatcher ^, Object ^) { done.set(); });
        watcher->Start();
        co_await Task<void>(done);
        watcher->Stop();
        for (auto id : *ids)
        {
            auto phone = co_await PhoneLine::FromIdAsync(id);
            if (!phone || phone->Transport != PhoneLineTransport::Cellular ||
                !phone->CellularDetails)
            {
                continue;
            }
            for (auto &line : lines)
            {
                if (line.slot == phone->CellularDetails->SimSlotIndex + 1)
                {
                    if (!phone->DisplayName->IsEmpty())
                    {
                        line.name = Std(phone->DisplayName);
                    }
                    line.color = phone->DisplayColor;
                    line.colored = line.color.A != 0;
                    line.video = Try(
                        [&]
                        {
                            return phone->VideoCallingCapabilities &&
                                   phone->VideoCallingCapabilities->IsVideoCallingCapable;
                        },
                        false);
                    m_phones[line.id] = phone;
                }
            }
        }
        std::stable_sort(lines.begin(), lines.end(),
                         [](Line const &a, Line const &b) { return a.slot < b.slot; });
        co_return lines;
    }
};

IStore &
Store()
{
    static WindowsStore store;
    return store;
}
} // namespace Microsoft::Apps::Messaging
