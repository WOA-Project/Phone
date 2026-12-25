/*++

Module Name:

    Notifications.cpp

Abstract:

    Notifications of messages and the badge of the tile.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Notifications.h"
#include "Items.h"
#include "Texts.h"

using namespace Windows::UI::Notifications;
using Windows::Data::Xml::Dom::XmlDocument;

namespace Microsoft::Apps::Messaging
{
static std::mutex watchedLock;
static std::wstring watched;

void
SetWatched(std::wstring const &conversation)
{
    std::lock_guard<std::mutex> hold(watchedLock);
    watched = conversation;
}

bool
IsWatched(std::wstring const &conversation)
{
    std::lock_guard<std::mutex> hold(watchedLock);
    return !conversation.empty() && watched == conversation;
}

static std::wstring
Xml(std::wstring const &text)
{
    std::wstring result;
    for (auto c : text)
    {
        switch (c)
        {
        case L'<':
            result += L"&lt;";
            break;
        case L'>':
            result += L"&gt;";
            break;
        case L'&':
            result += L"&amp;";
            break;
        case L'"':
            result += L"&quot;";
            break;
        default:
            if (c >= L' ' || c == L'\n')
            {
                result += c;
            }
        }
    }
    return result;
}

static std::wstring
Escaped(std::wstring const &text)
{
    return Std(WF::Uri::EscapeComponent(Str(text)));
}

/*++

Routine Description:

    Tags and groups are short, ids of messages are not.

--*/

static String ^
Short(std::wstring const &id)
{
    unsigned long long hash = 14695981039346656037ull;
    for (auto c : id)
    {
        hash = (hash ^ c) * 1099511628211ull;
    }
    wchar_t text[17];
    swprintf_s(text, L"%016llx", hash);
    return ref new String(text);
}

std::map<std::wstring,
         std::wstring>
ReadArguments(std::wstring const &text)
{
    std::map<std::wstring, std::wstring> result;
    if (text.empty())
    {
        return result;
    }
    try
    {
        auto decoder = ref new WF::WwwFormUrlDecoder(Str(text[0] == L'?' ? text.substr(1) : text));
        for (unsigned i = 0; i < decoder->Size; i++)
        {
            auto entry = decoder->GetAt(i);
            auto name = Std(entry->Name);
            for (auto &letter : name)
            {
                letter = towlower(letter);
            }
            result[name] = Std(entry->Value);
        }
    }
    catch (Platform::Exception ^)
    {
    }
    return result;
}

static Task<std::wstring>
NameOf(std::wstring number)
{
    auto person = co_await Store().Find(number);
    co_return person.name.empty() ? FormatNumber(number) : person.name;
}

/*++

Routine Description:

    The heading: who wrote, and to how many others if it is a group. A message that could not be
    sent names the ones it was for.

--*/

static Task<std::wstring>
Heading(Message message,
        std::vector<std::wstring> people)
{
    if (!message.incoming)
    {
        std::wstring names;
        for (auto &number : message.to)
        {
            auto name = co_await NameOf(number);
            names = names.empty() ? name
                                  : Format(L"ToastHeaderText_FailedMessageMultiRecipientsFormat",
                                           {names, name});
        }
        co_return names.empty() ? Std(Text(L"Toast_Fallback_HeaderText")) : names;
    }
    if (message.from.empty())
    {
        co_return Std(Text(L"Toast_Fallback_HeaderText"));
    }
    auto sender = co_await NameOf(message.from);
    std::vector<std::wstring> others;
    for (auto &number : people)
    {
        if (!SameNumber(number, message.from))
        {
            others.push_back(number);
        }
    }
    if (others.empty())
    {
        co_return sender;
    }
    if (others.size() == 1)
    {
        auto other = co_await NameOf(others[0]);
        co_return Format(L"ToastHeaderText_GroupRecipientFormat", {sender, other});
    }
    co_return Format(L"ToastHeaderText_MultiRecipientsFormat",
                     {sender, std::to_wstring(others.size())});
}

Task<void>
ShowMessage(Message message)
{
    auto id = message.conversation;
    if (id.empty())
    {
        id = co_await Store().ConversationOf(message);
    }
    if (IsWatched(id))
    {
        co_return;
    }
    auto found = co_await Store().GetConversation(id);
    if (!found.empty() && found[0].muted)
    {
        co_return;
    }
    auto heading =
        co_await Heading(message, found.empty() ? std::vector<std::wstring>() : found[0].people);
    auto lines = co_await Store().Lines();
    std::wstring image = L"toast", attribution;
    if (lines.size() > 1)
    {
        for (auto &line : lines)
        {
            if (line.id == message.line)
            {
                attribution = line.name;
                if (line.slot == 1 || line.slot == 2)
                {
                    image += L".dualsim" + std::to_wstring(line.slot);
                }
            }
        }
    }
    auto where = L"conversationId=" + Escaped(id) + L"&transportId=" + Escaped(message.line);
    auto xml =
        L"<toast launch=\"" + Xml(L"type=toast&page=chat&" + where) +
        L"\"><visual><binding template=\"ToastGeneric\"><image placement=\"appLogoOverride\" "
        L"src=\"ms-appx:///Assets/" +
        image + L".png\"/><text>" + Xml(heading) + L"</text><text>" + Xml(PreviewOf(message)) +
        L"</text>";
    if (!attribution.empty())
    {
        xml += L"<text placement=\"attribution\">" + Xml(attribution) + L"</text>";
    }
    xml += L"</binding></visual>";
    if (message.incoming && !message.noReply)
    {
        xml += L"<actions><input id=\"QuickActionInput\" type=\"text\" placeHolderContent=\"" +
               Xml(Std(Text(L"QuickAction_ReplyBox_HintText"))) +
               L"\"/><action activationType=\"background\" hint-inputId=\"QuickActionInput\" "
               L"imageUri=\"Assets/send.white.png\" content=\"" +
               Xml(Std(Text(L"QuickAction_BuddyButtonImageAlt"))) + L"\" arguments=\"" +
               Xml(L"type=reply&" + where) + L"\"/></actions>";
    }
    xml += L"<audio src=\"ms-winsoundevent:Notification.SMS\"/></toast>";
    auto document = ref new XmlDocument();
    document->LoadXml(Str(xml));
    auto toast = ref new ToastNotification(document);
    toast->Group = Short(id);
    toast->Tag = Short(message.id);
    ToastNotificationManager::CreateToastNotifier()->Show(toast);
}

void
ShowNotice(String ^title,
           String ^text)
{
    auto document = ref new XmlDocument();
    document->LoadXml(Str(L"<toast><visual><binding template=\"ToastGeneric\"><text>" +
                          Xml(Std(title)) + L"</text><text>" + Xml(Std(text)) +
                          L"</text></binding></visual></toast>"));
    ToastNotificationManager::CreateToastNotifier()->Show(ref new ToastNotification(document));
}

void
RemoveMessages(std::wstring const &conversation)
{
    try
    {
        ToastNotificationManager::History->RemoveGroup(Short(conversation));
    }
    catch (Platform::Exception ^)
    {
    } // nothing was shown
}
} // namespace Microsoft::Apps::Messaging
