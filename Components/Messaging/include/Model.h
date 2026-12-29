/*++

Module Name:

    Model.h

Abstract:

    The conversations of the app, its settings and the way from page to page.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Items.h"
#include "PrivacyRoute.h"
#include <optional>

namespace Microsoft::Apps::Messaging
{
//
// What a new message starts with.
//
struct NewMessage
{
    std::vector<std::wstring> to;
    std::wstring body;
    std::vector<Attachment> attachments;
    std::wstring line;
    std::wstring draft; // id of the message this goes on with
    Windows::ApplicationModel::DataTransfer::DataPackageView ^shared; // from another app
};

//
// The pages do not know each other. App.cpp fills this in.
//
struct Navigation
{
    std::function<void(std::wstring const &conversation)> chat;
    std::function<void(NewMessage)> compose;
    std::function<void()> search;
    std::function<void()> settings;
    std::function<void()> tiles; // one for each SIM or one for both
    std::function<void(MessageItem ^)> details;
    std::function<void(Recipients, std::wstring name)> people;
    std::function<void(Person, std::function<void(std::wstring)>)> numbers; // of a contact
    std::function<void(ContentItem ^)> viewer;
    std::function<void()> back;
    std::function<void()> list; // leaves the conversation
    std::function<bool()> isWide;
};

Navigation &
Go();

Task<std::optional<Privacy::ErrorType>>
OpenForegroundStores();

//
// All conversations, newest first. Lives as long as the program.
//
ref class Inbox sealed : Bindable
{
  internal:
    Inbox();
    Platform::Collections::Vector<Object ^> ^items;
    bool loaded = false;

    Task<void>
    Start();

    Task<void>
    Refresh();
    ConversationItem ^
    Find(std::wstring const &id);
    void
    SetCurrent(std::wstring const &id);

    //
    // Only the conversations of one line. Empty: all. False: it was so before.
    //
    bool
    SetLine(std::wstring const &line);

    std::wstring const &
    OnlyLine()
    {
        return m_line;
    }

    std::wstring const &
    Current()
    {
        return m_current;
    }

    //
    // On the thread of the window. Ends by itself when the owner is gone.
    //
    void
    Listen(Object ^owner,
           std::function<void(Change,
                              std::wstring const &)> changed);

    void
    Hide(std::wstring const &id); // deleted, but it can still be undone
    void
    Unhide(std::wstring const &id);

    bool
    IsHidden(std::wstring const &id)
    {
        return m_hidden.count(id) != 0;
    }

  private:
    struct Listener
    {
        Platform::WeakReference owner;
        std::function<void(Change, std::wstring const &)> changed;
    };

    std::vector<Listener> m_listeners;
    std::set<std::wstring> m_hidden;
    std::wstring m_current;
    std::wstring m_line;
    std::vector<ConversationItem ^> m_others; // of the other line
    bool m_busy = false;
    bool m_again = false;

    void
    OnChange(Change change,
             std::wstring const &id);
    Task<void>
    Merge();
};

Inbox ^
TheInbox();
} // namespace Microsoft::Apps::Messaging
