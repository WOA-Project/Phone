/*++

Module Name:

    Items.h

Abstract:

    What the lists show: conversations, messages and their contents.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Bindable.h"
#include "Chat.h"
#include "Places.h"
#include "State.h"

namespace Microsoft::Apps::Messaging
{
enum class ContentKind
{
    Text,
    Image,
    Animation,
    Video,
    Audio,
    Person,
    Location,
    File,
};

ContentKind
KindOf(Attachment const &attachment);

//
// A person or a number that a message goes to or comes from.
//
ref class Recipient sealed : Bindable
{
  internal:
    Recipient(std::wstring const &number);
    std::wstring number;
    std::wstring name;
    Contact ^contact;
    bool selected = false;
    Task<void>
    Resolve(); // looks for the contact

    String ^
    Representation() override
    {
        return Str(name);
    }

    std::vector<Property> const &
    Properties() override;
};

using Recipients = std::vector<Recipient ^>;

Recipient ^
FindRecipient(std::wstring const &number); // the same object for the same number
void
ForgetPeople(); // the contacts changed
std::wstring
Names(Recipients const &people,
      wchar_t const *delimiter);

ref class ConversationItem sealed : Bindable
{
  internal:
    ConversationItem(Conversation const &from);
    Conversation data;
    Recipients people;
    Message latest;
    bool deleted = false;
    bool current = false;

    property bool IsDraft
    {
        bool get()
        {
            return !latest.id.empty() && latest.status == ChatMessageStatus::Draft;
        }
    }

    Task<void>
    Refresh(); // reads the last message and the names
    std::wstring
    Name();
    std::wstring
    Preview();
    std::wstring
    LineName();
    std::vector<Property> const &
    Properties() override;

    String ^
    Representation() override
    {
        return Str(Name());
    }
};

ref class ContentItem sealed : Bindable
{
  internal:
    ContentItem(Attachment const &from,
                bool editing,
                bool incoming);
    ContentItem(Place const &from,
                bool editing,
                bool incoming);
    Attachment data;
    ContentKind kind;
    bool editing;
    bool incoming;
    bool enabled = true;
    long long time = 0; // of the message
    WUX::Media::ImageSource ^thumbnail;
    std::function<void()> textChanged;
    Place place; // of a Location
    Way way;

    std::wstring
    Label();
    String ^
    Icon();
    wchar_t const *
    TemplateName();
    Task<void>
    LoadThumbnail();
    Task<void>
    LoadWay();

    String ^
    Representation() override
    {
        return Str(kind == ContentKind::Text ? data.text : Label());
    }

    std::vector<Property> const &
    Properties() override;
};

ref class MessageItem sealed : Bindable
{
  internal:
    MessageItem(Message const &from,
                bool group);
    Message data;
    bool group; // shows the name of the sender
    bool selected = false;
    Recipient ^sender;
    Platform::Collections::Vector<Object ^> ^contents;

    void
    Set(Message const &from);
    bool
    IsTextOnly();
    std::wstring
    BodyText();
    std::wstring
    StatusText();
    std::wstring
    ActionText(); // empty: no action
    std::wstring
    TransferText(); // kind and size of a file of the chat service
    std::wstring
    Details(); // sender, kind, line and time
    bool
    IsDelivered();

    String ^
    Representation() override;

  private:
    void
    FillContents();
    void
    AppendText(std::wstring const &body);
};

std::wstring
DescribeLine(std::wstring const &line,
             bool withNumber = false); // empty with one SIM only
std::wstring
PreviewOf(Message const &message);
std::wstring
EventText(Message const &message); // empty: it is not about who is in a group

bool
HasLineColor(std::wstring const &line,
             Windows::UI::Color &color);

WUX::Media::Brush ^
LineBrush(std::wstring const &line,
          wchar_t const *otherwise,
          bool sent = false);
} // namespace Microsoft::Apps::Messaging
