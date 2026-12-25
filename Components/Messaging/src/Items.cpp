/*++

Module Name:

    Items.cpp

Abstract:

    What the lists show: conversations, messages and their contents.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Items.h"
#include "Texts.h"
#include "ViewParts.h"

using WUX::Media::Imaging::BitmapImage;

namespace Microsoft::Apps::Messaging
{
static std::map<std::wstring,
                Recipient ^> &
KnownPeople()
{
    return PerWindow<std::map<std::wstring, Recipient ^>>();
}

/*++

Routine Description:

    The first line has the colours of the theme. Every other one has its own, except in high
contrast.

--*/

bool
HasLineColor(std::wstring const &line,
             Windows::UI::Color &color)
{
    auto found = FindLine(line);
    if (!found || !found->colored || found->id == CurrentLines()[0].id || IsHighContrast())
    {
        return false;
    }
    color = found->color;
    return true;
}

/*++

Routine Description:

    The colour of a line, or a brush of the theme. A sent message is paler than one that came in.

--*/

WUX::Media::Brush ^
LineBrush(std::wstring const &line,
          wchar_t const *otherwise,
          bool sent)
{
    Windows::UI::Color color;
    if (!HasLineColor(line, color))
    {
        return Resource<WUX::Media::Brush>(otherwise);
    }
    if (sent)
    {
        auto dark = WUX::Application::Current->RequestedTheme == WUX::ApplicationTheme::Dark;
        color.A = static_cast<unsigned char>(255 * (dark ? 0.4f : 0.3f));
    }
    return ref new WUX::Media::SolidColorBrush(color);
}

std::wstring
DescribeLine(std::wstring const &line,
             bool withNumber)
{
    auto found = FindLine(line);
    if (CurrentLines().size() < 2 || !found)
    {
        return L"";
    }
    return withNumber && !found->number.empty() ? Format(L"LineItem_DetailLineDisplayText",
                                                         {found->name, FormatNumber(found->number)})
                                                : found->name;
}

Recipient::Recipient(std::wstring const &from)
    : number(from),
      name(FormatNumber(from))
{
}

std::vector<Property> const &
Recipient::Properties()
{
    static std::vector<Property> const all = {
        {L"DisplayName",
         [](Bindable ^o) -> Object ^ { return BoxText(Str(safe_cast<Recipient ^>(o)->name)); }},
        {L"RecipientName",
         [](Bindable ^o) -> Object ^ { return BoxText(Str(safe_cast<Recipient ^>(o)->name)); }},
        //
        // The pages go through the view models of the original to get to the contact.
        //
        {L"DataModel", [](Bindable ^o) -> Object ^ { return o; }},
        {L"Recipient", [](Bindable ^o) -> Object ^ { return o; }},
        {L"Contact", [](Bindable ^o) -> Object ^ { return o; }},
        {L"RecipientContact",
         [](Bindable ^o) -> Object ^ { return safe_cast<Recipient ^>(o)->contact; }},
    };
    return all;
}

Task<void>
Recipient::Resolve()
{
    auto self = this;
    auto person = co_await Store().Find(self->number);
    self->contact = person.contact;
    self->name = person.name.empty() ? FormatNumber(self->number) : person.name;
    self->Notify({L"DisplayName", L"RecipientName", L"RecipientContact"});
}

Recipient ^
FindRecipient(std::wstring const &number)
{
    auto key = IsNumber(number) ? OnlyDigits(number) : number;
    auto &found = KnownPeople()[key];
    if (!found)
    {
        found = ref new Recipient(number);
        Start(found->Resolve());
    }
    return found;
}

void
ForgetPeople()
{
    for (auto &known : KnownPeople())
    {
        Start(known.second->Resolve());
    }
}

std::wstring
Names(Recipients const &people,
      wchar_t const *delimiter)
{
    std::wstring result;
    for (auto person : people)
    {
        result += (result.empty() ? L"" : Std(Text(delimiter))) + person->name;
    }
    return result;
}

ContentKind
KindOf(Attachment const &attachment)
{
    auto starts = [&](wchar_t const *with)
    { return !_wcsnicmp(attachment.mime.c_str(), with, wcslen(with)); };
    if (starts(L"text/plain"))
    {
        return ContentKind::Text;
    }
    if (starts(L"image/gif"))
    {
        return ContentKind::Animation;
    }
    if (starts(L"image/"))
    {
        return ContentKind::Image;
    }
    if (starts(L"video/"))
    {
        return ContentKind::Video;
    }
    if (starts(L"audio/") || starts(L"application/ogg"))
    {
        return ContentKind::Audio;
    }
    if (starts(L"text/vcard") || starts(L"text/x-vcard"))
    {
        return ContentKind::Person;
    }
    return ContentKind::File;
}

std::wstring
PreviewOf(Message const &message)
{
    auto place = false;
    std::wstring text = EventText(message);
    if (!text.empty())
    {
        return text;
    }
    for (auto &part : SplitPlaces(Trim(message.body)))
    {
        place = place || part.isPlace;
        text += (text.empty() ? L"" : L"\r\n") + part.text;
    }
    if (text.empty() && place)
    {
        text = Std(Text(L"Location_Shared_Text"));
    }
    if (text.empty())
    {
        for (auto &attachment : message.attachments)
        {
            if (KindOf(attachment) == ContentKind::Text && !Trim(attachment.text).empty())
            {
                text = Trim(attachment.text);
                break;
            }
        }
    }
    if (text.empty() && (!message.attachments.empty() || message.kind == MessageKind::File))
    {
        text = Std(Text(L"MessageItem_DefaultMMSPreviewText"));
    }
    if (text.empty())
    {
        text = Trim(message.subject);
    }
    if (message.status == ChatMessageStatus::Draft)
    {
        return text.empty() ? Std(Text(L"DraftMessage_EmptyPreviewText"))
                            : Format(L"DraftMessage_PreviewTextFormat", {text});
    }
    if (message.status == ChatMessageStatus::SendFailed ||
        message.status == ChatMessageStatus::SendRetryNeeded)
    {
        return Format(L"MessageItem_PreviewTextFailedFormat", {text});
    }
    if (text.empty())
    {
        switch (message.status)
        {
        case ChatMessageStatus::ReceiveDownloadNeeded:
        case ChatMessageStatus::ReceiveDownloading:
        case ChatMessageStatus::ReceiveDownloadFailed:
        case ChatMessageStatus::ReceiveRetryNeeded:
            return Std(Text(L"MessageItem_DefaultMMSPreviewText"));
        }
    }
    return text;
}

std::wstring
EventText(Message const &message)
{
    auto named = [&](wchar_t const *id)
    {
        auto text = Std(Text(id));
        auto at = text.find(L"%s");
        if (at != std::wstring::npos)
        {
            text.replace(at, 2, FindRecipient(message.from)->name);
        }
        return text;
    };
    switch (message.kind)
    {
    case MessageKind::Left:
        return Std(Text(L"RCSConversation_MeLeftConversation"));
    case MessageKind::OtherJoined:
        return named(L"RCSConversation_ParticipantJoinedConversationFormat");
    case MessageKind::OtherLeft:
        return named(L"RCSConversation_ParticipantLeftConversationFormat");
    default:
        return L"";
    }
}

ConversationItem::ConversationItem(Conversation const &from) : data(from)
{
}

Task<void>
ConversationItem::Refresh()
{
    auto self = this;
    self->people.clear();
    for (auto &number : self->data.people)
    {
        self->people.push_back(FindRecipient(number));
    }
    auto found = self->data.latest.empty() ? co_await Store().Messages(self->data.id, L"", 1)
                                           : co_await Store().GetMessage(self->data.latest);
    self->latest = found.empty() ? Message() : found[0];
    self->Notify({L"DisplayName", L"PreviewText", L"DisplayTime", L"RecipientList",
                  L"LineAttributionText", L"IsUnread", L"IsMuted", L"Contact"});
}

std::wstring
ConversationItem::Name()
{
    if (people.empty())
    {
        return Std(Text(L"Compose_PageTitle"));
    }
    if (people.size() > 1 && !data.subject.empty())
    {
        return data.subject;
    }
    return Names(people, L"ConversationItem_RecipientListDelimiter");
}

std::wstring
ConversationItem::Preview()
{
    return PreviewOf(latest);
}

std::vector<Property> const &
ConversationItem::Properties()
{
    static std::vector<Property> const all = {
        {L"IsMuted",
         [](Bindable ^o) -> Object ^ { return safe_cast<ConversationItem ^>(o)->data.muted; }},
    };
    return all;
}

std::wstring
ConversationItem::LineName()
{
    return DescribeLine(latest.line);
}

ContentItem::ContentItem(Attachment const &from,
                         bool edit,
                         bool in)
    : data(from),
      kind(KindOf(from)),
      editing(edit),
      incoming(in)
{
}

ContentItem::ContentItem(Place const &from,
                         bool edit,
                         bool in)
    : kind(ContentKind::Location),
      editing(edit),
      incoming(in),
      place(from)
{
}

std::wstring
ContentItem::Label()
{
    switch (kind)
    {
    case ContentKind::Image:
    case ContentKind::Animation:
        return Std(Text(L"Content_ImageAttachment"));
    case ContentKind::Video:
        return Std(Text(L"Content_VideoAttachment"));
    case ContentKind::Audio:
        return Std(Text(L"Content_AudioAttachment"));
    case ContentKind::Location:
        return PlaceName(place);
    case ContentKind::Person:
        return data.name.empty() || !editing ? Std(Text(L"Content_ContactAttachment")) : data.name;
    default:
        return data.name.empty() ? Std(Text(L"Content_FileAttachment")) : data.name;
    }
}

String ^
ContentItem::Icon()
{
    switch (kind)
    {
    case ContentKind::Image:
    case ContentKind::Animation:
        return L"\xE91B";
    case ContentKind::Video:
        return L"\xE714";
    case ContentKind::Audio:
        return L"\xE8D6";
    case ContentKind::Person:
        return L"\xE77B";
    case ContentKind::Location:
        return L"\xE816";
    default:
        return L"\xE7C3";
    }
}

wchar_t const *
ContentItem::TemplateName()
{
    if (kind == ContentKind::Text)
    {
        return editing ? L"ContentTextBoxTemplateResource" : L"ContentTextTemplateResource";
    }
    switch (kind)
    {
    case ContentKind::Image:
        return L"ContentThumbnailTemplateResource";
    case ContentKind::Location:
        return L"ContentLocationTemplateResource";
    case ContentKind::Animation:
        return L"ContentEmbeddedPlayerTemplateResource";
    case ContentKind::Video:
        return editing ? L"ContentEditIconTemplateResource" : L"ContentInlineVideoTemplateResource";
    case ContentKind::Audio:
        return editing ? L"ContentEditIconTemplateResource" : L"ContentInlineAudioTemplateResource";
    default:
        return editing ? L"ContentEditIconTemplateResource" : L"ContentIconTemplateResource";
    }
}

Task<void>
ContentItem::LoadThumbnail()
{
    auto self = this;
    auto from = self->data.thumbnail && self->kind != ContentKind::Animation ? self->data.thumbnail
                                                                             : self->data.data;
    if (self->thumbnail || !from ||
        (self->kind != ContentKind::Image && self->kind != ContentKind::Animation))
    {
        co_return;
    }
    auto bitmap = ref new BitmapImage();
    bitmap->DecodePixelWidth = self->kind == ContentKind::Image ? 254 : 0;
    bitmap->DecodePixelType = WUX::Media::Imaging::DecodePixelType::Logical;
    auto stream = co_await from->OpenReadAsync();
    co_await bitmap->SetSourceAsync(stream);
    self->thumbnail = bitmap;
    self->Notify({L"Thumbnail", L"ShowThumbnail"});
}

/*++

Routine Description:

    How far the place is, for a place that somebody sent.

--*/

Task<void>
ContentItem::LoadWay()
{
    auto self = this;
    if (self->kind != ContentKind::Location || !self->incoming || self->editing ||
        !self->way.text.empty())
    {
        co_return;
    }
    try
    {
        self->way = co_await FindWay(self->place);
    }
    catch (Platform::Exception ^)
    {
    } // the map is there without it
    self->Notify({L"MapDirectionsTimeEstimation"});
}

std::vector<Property> const &
ContentItem::Properties()
{
#define CONTENT(Name, Value)                                                                       \
    {                                                                                              \
        Name, [](Bindable ^o) -> Object ^                                                          \
        {                                                                                          \
            auto item = safe_cast<ContentItem ^>(o);                                               \
            return Value;                                                                          \
        }                                                                                          \
    }
    static std::vector<Property> const all = {
        CONTENT(L"Icon", item->Icon()),
        CONTENT(L"Thumbnail", item->thumbnail),
        CONTENT(L"ShowThumbnail", item->thumbnail != nullptr),
        CONTENT(L"IsSizeVisible", item->editing && item->data.size > 0),
        CONTENT(L"IsProcessing", !item->enabled),
        CONTENT(L"HasInlineVideo", item->kind == ContentKind::Video),
        CONTENT(L"HasRichText", true),
        CONTENT(L"Location", item->kind == ContentKind::Location ? PointOf(item->place) : nullptr),
        CONTENT(L"MapDirectionsTimeEstimation",
                item->way.text.empty() ? nullptr : Str(item->way.text)),
        CONTENT(L"MapDirectionsUrl", item->kind == ContentKind::Location && item->incoming
                                         ? Str(WayLink(item->place, item->way.walk))
                                         : nullptr),
        CONTENT(L"MapGetDirectionsLink", Messaging::Text(L"LocationSharing_DirectionsLink")),
        CONTENT(L"IsIncoming", item->incoming),
        CONTENT(L"IsEnabled", item->enabled),
        {L"Text",
         [](Bindable ^o) -> Object ^
         {
             auto item = safe_cast<ContentItem ^>(o);
             return BoxText(Str(item->kind == ContentKind::Text ? item->data.text : item->Label()));
         },
         [](Bindable ^o, Object ^value)
         {
             auto item = safe_cast<ContentItem ^>(o);
             auto text = As<String>(value);
             auto fresh = text ? Std(text) : L"";
             if (fresh != item->data.text)
             {
                 item->data.text = fresh;
                 if (item->textChanged)
                 {
                     item->textChanged();
                 }
             }
         }},
    };
#undef CONTENT
    return all;
}

MessageItem::MessageItem(Message const &from,
                         bool in)
    : group(in)
{
    Set(from);
}

void
MessageItem::Set(Message const &from)
{
    auto sameContents =
        contents && from.body == data.body && from.attachments.size() == data.attachments.size();
    data = from;
    if (data.incoming && !data.from.empty())
    {
        sender = FindRecipient(data.from);
    }
    if (!sameContents)
    {
        FillContents();
    }
    Notify({L"MessageContent", L"Status", L"StatusActionText", L"Sender", L"TimestampText"});
}

void
MessageItem::FillContents()
{
    contents = ref new Platform::Collections::Vector<Object ^>();
    auto event = EventText(data);
    if (!event.empty())
    {
        Attachment text;
        text.mime = L"text/plain";
        text.text = event;
        contents->Append(ref new ContentItem(text, false, data.incoming));
        return;
    }
    if (!data.body.empty())
    {
        auto written = false;
        for (auto &part : data.attachments)
        {
            written = written || (KindOf(part) == ContentKind::Text && part.text == data.body);
        }
        if (!written)
        {
            AppendText(data.body);
        }
    }
    for (auto &part : data.attachments)
    {
        if (!_wcsicmp(part.mime.c_str(), L"application/smil") ||
            (KindOf(part) == ContentKind::Text && part.text.empty()))
        {
            continue; // the order of the parts is good enough
        }
        if (KindOf(part) == ContentKind::Text)
        {
            AppendText(part.text);
            continue;
        }
        contents->Append(ref new ContentItem(part, false, data.incoming));
    }
}

void
MessageItem::AppendText(std::wstring const &body)
{
    for (auto &part : SplitPlaces(body))
    {
        if (part.isPlace)
        {
            contents->Append(ref new ContentItem(part.place, false, data.incoming));
            continue;
        }
        Attachment text;
        text.mime = L"text/plain";
        text.text = part.text;
        auto item = ref new ContentItem(text, false, data.incoming);
        item->time = data.time;
        contents->Append(item);
    }
}

bool
MessageItem::IsTextOnly()
{
    if (contents->Size > 1)
    {
        return false;
    }
    return !contents->Size ||
           safe_cast<ContentItem ^>(contents->GetAt(0))->kind == ContentKind::Text;
}

std::wstring
MessageItem::BodyText()
{
    std::wstring result;
    for (Object ^content : contents)
    {
        auto item = safe_cast<ContentItem ^>(content);
        if (item->kind == ContentKind::Text)
        {
            result += (result.empty() ? L"" : L"\r\n") + item->data.text;
        }
    }
    return result;
}

bool
MessageItem::IsDelivered()
{
    return !data.incoming && !data.delivered.empty();
}

/*++

Routine Description:

    GetStatusActionsAndHandlers of the original.

--*/

std::wstring
MessageItem::StatusText()
{
    switch (data.status)
    {
    case ChatMessageStatus::Sending:
        return Std(Text(L"MessageItemStatus_Sending"));
    case ChatMessageStatus::Sent:
        if (!data.readBy.empty())
        {
            return Std(Text(L"MessageItemStatus_Read"));
        }
        if (data.delivered.empty())
        {
            return L"";
        }
        if (data.to.size() < 2)
        {
            return Std(Text(L"MessageItemStatus_Delivered"));
        }
        return data.delivered.size() < data.to.size()
                   ? Format(L"MessageItemStatus_PartialDelivered",
                            {std::to_wstring(data.delivered.size())})
                   : Std(Text(L"MessageItemStatus_DeliveredToAll"));
    case ChatMessageStatus::SendRetryNeeded:
        return Std(Text(L"MessageItemStatus_SendRetryNeeded"));
    case ChatMessageStatus::SendFailed:
        return Std(Text(L"MessageItemStatus_SendFailed"));
    case ChatMessageStatus::ReceiveDownloadFailed:
    case ChatMessageStatus::ReceiveRetryNeeded:
        return Std(Text(L"MessageItemStatus_ReceiveDownloadFailed"));
    case ChatMessageStatus::ReceiveDownloading:
        return Std(Text(L"MessageItemStatus_ReceiveDownloading"));
    case ChatMessageStatus::Declined:
        return Std(Text(L"MessageItemStatus_Declined"));
    case ChatMessageStatus::Cancelled:
    case ChatMessageStatus::Recalled:
        return Std(Text(L"MessageItemStatus_Cancelled"));
    default:
        return L"";
    }
}

std::wstring
MessageItem::ActionText()
{
    if (data.kind == MessageKind::File && (data.status == ChatMessageStatus::Sending ||
                                           data.status == ChatMessageStatus::ReceiveDownloading))
    {
        return Std(Text(L"MessageItemStatus_Action_Cancel"));
    }
    switch (data.status)
    {
    case ChatMessageStatus::SendRetryNeeded:
        return Std(Text(L"MessageItemStatus_Action_RetrySend"));
    case ChatMessageStatus::ReceiveDownloadNeeded:
        return Std(Text(L"MessageItemStatus_Action_Download"));
    case ChatMessageStatus::ReceiveRetryNeeded:
        return Std(Text(L"MessageItemStatus_Action_RetryDownload"));
    default:
        return L"";
    }
}

std::wstring
MessageItem::TransferText()
{
    if (data.kind != MessageKind::File)
    {
        return L"";
    }
    switch (data.status)
    {
    case ChatMessageStatus::Sending:
    case ChatMessageStatus::SendRetryNeeded:
    case ChatMessageStatus::SendFailed:
    case ChatMessageStatus::ReceiveDownloadNeeded:
    case ChatMessageStatus::ReceiveDownloadFailed:
    case ChatMessageStatus::ReceiveDownloading:
        break;
    default:
        return L"";
    }
    if (data.attachments.empty())
    {
        return L"";
    }
    auto item = ref new ContentItem(data.attachments[0], false, data.incoming);
    auto size = data.downloadSize ? data.downloadSize : data.attachments[0].size;
    std::wstring shown;
    if (size)
    {
        auto large = size >= 1024 * 1024;
        auto unit = large ? 1024.0 * 1024 : 1024.0;
        wchar_t number[32];
        swprintf_s(number, large ? L"%.1f" : L"%.0f", (std::max)(size / unit, large ? 0.1 : 1.0));
        shown = Format(L"MessageItem_ContentsTransferContentSizeFormat",
                       {number, Std(Text(large ? L"MessageItem_Suffix_Megabyte"
                                               : L"MessageItem_Suffix_Kilobyte"))});
    }
    return Trim(Format(L"MessageItemType_ContentsTransferFormat", {item->Label(), shown}));
}

std::wstring
MessageItem::Details()
{
    std::wstring result;
    auto add = [&](std::wstring const &part)
    {
        if (!part.empty())
        {
            result += result.empty() ? part : Format(L"Metadata_Separator", {part});
        }
    };
    if (group && sender)
    {
        add(sender->name);
    }
    add(MessageTime(data.time));
    add(DescribeLine(data.line));
    if (data.automatic)
    {
        add(Std(Text(L"MessageItemType_AutoReply")));
    }
    else if (data.duringQuietHours)
    {
        add(Std(Text(L"MessageItemType_ReceivedDuringQuietHours")));
    }
    if (data.onSim)
    {
        add(Std(Text(L"MessageItem_SimMessage")));
    }
    return result;
}

/*++

Routine Description:

    What a screen reader says.

--*/

String ^
MessageItem::Representation()
{
    auto result = Std(
        Text(data.incoming ? L"MessageItem_ReceivedMessageTag" : L"MessageItem_SentMessageTag"));
    for (auto &part :
         {sender ? sender->name : std::wstring(), PreviewOf(data), StatusText(), Details()})
    {
        result += part.empty() ? L"" : L", " + part;
    }
    return Str(result);
}
} // namespace Microsoft::Apps::Messaging
