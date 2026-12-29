/*++

Module Name:

    Chat.h

Abstract:

    Messages, conversations, lines and people, and where they come from.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"
#include "GroupWarning.h"

namespace Microsoft::Apps::Messaging
{
using WAC::ChatMessageStatus;
using Windows::ApplicationModel::Contacts::Contact;

struct Attachment
{
    std::wstring mime;
    std::wstring name;
    std::wstring text; // of a text part
    WSS::IRandomAccessStreamReference ^data;
    WSS::IRandomAccessStreamReference ^thumbnail;
    unsigned long long size = 0;
};

//
// What a message is, apart from a text: a file that comes over the chat service, or news about who
// is in a group.
//
enum class MessageKind
{
    Standard,
    File,
    Joined,
    Left,
    OtherJoined,
    OtherLeft,
};

struct Message
{
    std::wstring id;
    std::wstring line;         // id of the transport
    std::wstring conversation; // to send: only for a group of the chat service
    std::wstring from;
    std::vector<std::wstring> to;
    std::wstring body;
    std::wstring subject;
    std::vector<Attachment> attachments;
    long long time = 0;
    ChatMessageStatus status = ChatMessageStatus::Draft;
    bool incoming = false;
    bool read = false;
    bool seen = false;
    bool mms = false;
    bool rcs = false; // over the chat service
    MessageKind kind = MessageKind::Standard;
    unsigned long long downloadSize = 0; // of a file that is not here yet
    double progress = 0;                 // of a file on its way, from 0 to 1
    bool onSim = false;
    bool automatic = false;
    bool duringQuietHours = false;
    bool noReply = false;
    bool noForward = false;
    bool quiet = false; // no notification
    WAC::ChatTransportErrorCodeCategory errorKind = WAC::ChatTransportErrorCodeCategory::None;
    WAC::ChatTransportInterpretedErrorCode error = WAC::ChatTransportInterpretedErrorCode::None;
    int errorCode = 0;
    std::map<std::wstring, ChatMessageStatus> recipients;
    std::vector<std::wstring> delivered;
    std::vector<std::wstring> readBy;
};

struct Conversation
{
    std::wstring id;
    std::wstring contactId; // only for a conversation threaded by contact
    std::vector<std::wstring> people;
    std::wstring subject;
    std::wstring latest; // id of the message
    bool unread = false;
    bool muted = false;
    bool group = false; // of the chat service, which keeps a name and the members
    bool threadedByParticipants = false;
};

//
// The chat service (RCS) of the operator on a line. SMS and MMS take over whenever it cannot carry
// a message.
//
struct ChatService
{
    bool active = false;
    bool chat = false;
    bool groups = false;
    bool files = false;
    bool keepsChat = false; // delivers later when the other phone is off
    bool keepsFiles = false;
    bool needsNumber = false; // the service does not know the number of the SIM
    unsigned deliverySeconds = 300;
    unsigned composingSeconds = 15;
    unsigned maxFileKilobytes = 0;
    unsigned maxRecipients = 0;
};

//
// What the phone of somebody else can do with the chat service.
//
struct Abilities
{
    bool chat = false;
    bool files = false;
    bool online = false;
    bool integrated = false; // it gets every message this way, even when it is off
};

//
// A message of the operator about the chat service. The user has to choose an answer.
//
struct ServiceNotice
{
    std::wstring line;
    std::wstring title;
    std::wstring text;
    std::vector<std::wstring> answers;
    std::function<Task<void>(unsigned)> reply;
};

//
// An account state provider can supply a link for the About control.
// The Windows messaging lines have no attribution data of their own.
//
struct OssAttributionsInfo
{
    std::wstring label;
    std::wstring source;
};

struct Line
{
    std::wstring id; // of the transport
    std::wstring name;
    std::wstring number;
    int slot = 0; // 0 is not known
    Windows::UI::Color color{};
    bool colored = false;
    bool active = false;
    bool mms = false;
    bool groupWarningRequired = GroupWarning::DefaultRequired;
    bool hasMultiLine = false;
    bool video = false; // calls with a picture
    ChatService service;
    unsigned maxKilobytes = 0;
    unsigned maxRecipients = 0;
    unsigned maxAttachments = 0;
    std::shared_ptr<OssAttributionsInfo const> ossAttributions;
};

//
// The answer of Windows about a message that is still being written.
//
struct Validation
{
    WAC::ChatMessageValidationStatus status = WAC::ChatMessageValidationStatus::Valid;
    unsigned parts = 0;
    unsigned maxParts = 0;
    unsigned left = 0; // characters in the last part
};

struct Number
{
    std::wstring number;
    std::wstring label;
};

struct Person
{
    Contact ^contact;
    std::wstring name;
    std::vector<Number> numbers;
};

enum class BlockState
{
    Unknown,
    Unblocked,
    Blocked,
};

enum class Change
{
    Message,
    MessageGone,
    Conversation,
    ConversationGone,
    Lines,
    Typing, // somebody in the conversation started or stopped
    Notice, // from the operator
    Clock,  // the time zone is another one
    All,
};

//
// Store.cpp has the one of Windows.
//
struct IStore
{
    virtual ~IStore() = default;

    //
    // False: the user or Windows does not let the app in.
    //
    virtual Task<bool>
    Open() = 0;

    //
    // The foreground requests both stores before it opens a window.
    //
    virtual void
    UseStores(WAC::ChatMessageStore ^messages,
              Windows::ApplicationModel::Contacts::ContactStore ^contacts) = 0;

    virtual Task<std::vector<Line>>
    Lines() = 0;
    virtual Task<std::vector<Conversation>>
    Conversations() = 0;
    virtual Task<std::vector<Conversation>>
    GetConversation(std::wstring id) = 0; // none or one
    virtual Task<std::wstring>
    FindContactThread(std::wstring contactId) = 0; // existing conversation id, or empty

    //
    // Newest first. The messages after the one with this id, or from the start.
    //
    virtual Task<std::vector<Message>>
    Messages(std::wstring conversation,
             std::wstring after,
             unsigned count) = 0;
    virtual Task<std::vector<Message>>
    GetMessage(std::wstring id) = 0; // none or one
    virtual Task<std::vector<Message>>
    Search(std::wstring text,
           unsigned count) = 0;
    virtual Task<std::wstring>
    ConversationOf(Message message) = 0; // existing conversation id, or empty

    virtual Task<std::wstring>
    Send(Message message) = 0; // the conversation it went to, empty: not known
    virtual Task<void>
    Save(Message message) = 0;
    virtual Task<void>
    Retry(std::wstring id) = 0;
    virtual Task<void>
    Download(std::wstring id) = 0;
    virtual Task<void>
    Delete(std::wstring id) = 0;
    virtual Task<void>
    DeleteConversation(std::wstring id) = 0;
    virtual Task<void>
    MarkRead(std::wstring conversation) = 0;
    virtual Task<void>
    Mute(std::wstring conversation,
         bool mute) = 0;
    virtual Task<unsigned>
    Unseen(std::wstring line) = 0; // messages that came since the app was last open
    virtual Task<void>
    MarkSeen() = 0;
    virtual Task<bool>
    CanSee(std::wstring line,
           std::wstring number) = 0; // whether the other phone takes video calls
    virtual Task<bool>
    Call(std::wstring line,
         std::wstring number,
         bool video) = 0; // false: there is no line of the phone for it

    //
    // The chat service.
    //
    virtual Task<Abilities>
    AbilitiesOf(std::wstring line,
                std::wstring number,
                bool ask) = 0; // false: what is known, true: asks the network
    virtual Task<void>
    Watch(std::wstring conversation) = 0; // tells who types in it, empty: ends that
    virtual std::vector<std::wstring>
    Typing() = 0; // the numbers of those who do
    virtual Task<void>
    TellTyping(std::wstring line,
               std::wstring number,
               bool typing) = 0; // in the conversation that is watched
    virtual Task<void>
    LeaveGroup(std::wstring conversation) = 0;
    virtual Task<bool>
    Cancel(std::wstring id) = 0; // a file that is on its way or was offered
    virtual std::vector<ServiceNotice>
    TakeNotices() = 0;

    virtual Validation
    Validate(Message const &message) = 0;

    //
    // Asks Windows to hand new messages to this app. False: there is no line yet. text: takes the
    // first line for texts instead of the first of all.
    //
    virtual Task<bool>
    BecomeDefault(bool text) = 0;
    virtual Task<bool>
    IsEmergency(std::wstring number) = 0;

    //
    // What Skype left behind when it was a part of this app. Only the calls and contacts that this
    // app itself wrote are meant. An error: it could not be deleted.
    //
    virtual Task<void>
    DeletePrivateMessages() = 0;
    virtual Task<void>
    DeleteOwnCalls() = 0;
    virtual Task<void>
    DeleteOwnContacts() = 0;

    virtual Task<Person>
    Find(std::wstring number) = 0; // without a contact: only the number
    virtual Task<Person>
    FindByAddress(std::wstring address) = 0; // first result for the protocol address
    virtual Task<Person>
    FindById(std::wstring id) = 0;
    virtual Task<std::vector<Person>>
    Suggest(std::wstring text) = 0;
    virtual Task<std::vector<Person>>
    Pick() = 0; // none or one
    virtual bool
    CanBlock() = 0;
    virtual bool
    ShowBlockedMessages() = 0;
    virtual Task<BlockState>
    BlockingState(std::wstring number) = 0;
    virtual Task<bool>
    Block(std::wstring number,
          bool block) = 0; // Windows opened the confirmation, the user may still cancel

    void
    Listen(std::function<void(Change,
                              std::wstring const &)> call)
    {
        std::lock_guard<std::mutex> hold(m_lock);
        m_listeners.push_back(std::move(call));
    }

    void
    Tell(Change change,
         std::wstring const &id) // any thread
    {
        std::vector<std::function<void(Change, std::wstring const &)>> listeners;
        {
            std::lock_guard<std::mutex> hold(m_lock);
            listeners = m_listeners;
        }
        for (auto &listener : listeners)
        {
            listener(change, id);
        }
    }

  private:
    std::mutex m_lock;
    std::vector<std::function<void(Change, std::wstring const &)>> m_listeners;
};

IStore &
Store();

//
// Whether the chat service carries the message, SMS does everything else. An existing conversation
// is a group of the service or not. ask: also asks the network about the other phone.
//
Task<bool>
ServiceCarries(Message message,
               bool existing,
               bool group,
               bool ask);
Task<std::wstring>
SendAll(Message message); // the conversation, empty: not known
} // namespace Microsoft::Apps::Messaging
