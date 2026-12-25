/*++

Module Name:

    Model.cpp

Abstract:

    The conversations of the app, its settings and the way from page to page.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Model.h"
#include "Texts.h"

using Platform::Collections::Vector;
using Windows::Storage::ApplicationData;

namespace Microsoft::Apps::Messaging
{
Navigation &
Go()
{
    return PerWindow<Navigation>();
}

Object ^
Setting(wchar_t const *name)
{
    return ApplicationData::Current->LocalSettings->Values->Lookup(ref new String(name));
}

void
SetSetting(wchar_t const *name,
           Object ^value)
{
    ApplicationData::Current->LocalSettings->Values->Insert(ref new String(name), value);
}

Inbox ^
TheInbox()
{
    struct Holder
    {
        Inbox ^inbox = ref new Inbox();
    };

    return PerWindow<Holder>().inbox;
}

Inbox::Inbox() : items(ref new Vector<Object ^>())
{
}

Task<bool>
Inbox::Start()
{
    auto self = this;
    if (self->loaded)
    {
        co_return true;
    }
    if (!co_await Store().Open())
    {
        co_return false;
    }
    CurrentLines() = co_await Store().Lines();
    auto dispatcher = WUX::Window::Current->Dispatcher;
    Store().Listen(
        [self, dispatcher](Change change, std::wstring const &id)
        {
            try
            {
                dispatcher->RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,
                                     ref new Windows::UI::Core::DispatchedHandler(
                                         [self, change, id] { self->OnChange(change, id); }));
            }
            catch (Platform::Exception ^)
            {
            } // the window for sharing is gone
        });
    self->loaded = true;
    co_await self->Refresh();
    co_return true;
}

ConversationItem ^
Inbox::Find(std::wstring const &id)
{
    for (Object ^each : items)
    {
        auto item = safe_cast<ConversationItem ^>(each);
        if (item->data.id == id)
        {
            return item;
        }
    }
    return nullptr;
}

void
Inbox::SetCurrent(std::wstring const &id)
{
    if (id == m_current)
    {
        return;
    }
    auto before = Find(m_current), now = Find(id);
    m_current = id;
    if (before)
    {
        before->current = false;
        before->Notify({L"IsCurrent"});
    }
    if (now)
    {
        now->current = true;
        now->Notify({L"IsCurrent"});
    }
}

bool
Inbox::SetLine(std::wstring const &line)
{
    if (line == m_line)
    {
        return false;
    }
    m_line = line;
    ::Start(Refresh());
    return true;
}

void
Inbox::Listen(Object ^owner,
              std::function<void(Change,
                                 std::wstring const &)> changed)
{
    m_listeners.push_back(Listener{Platform::WeakReference(owner), std::move(changed)});
}

void
Inbox::Hide(std::wstring const &id)
{
    m_hidden.insert(id);
    ::Start(Refresh());
}

void
Inbox::Unhide(std::wstring const &id)
{
    m_hidden.erase(id);
    ::Start(Refresh());
}

/*++

Routine Description:

    A message often changes several times within a moment. While the list is being read again, more
    changes only make it read once more.

--*/

Task<void>
Inbox::Refresh()
{
    auto self = this;
    if (self->m_busy)
    {
        self->m_again = true;
        co_return;
    }
    self->m_busy = true;
    do
    {
        self->m_again = false;
        try
        {
            co_await self->Merge();
        }
        catch (Platform::Exception ^)
        {
        }
    } while (self->m_again);
    self->m_busy = false;
    self->Notify({L"Items"});
}

Task<void>
Inbox::Merge()
{
    auto self = this;
    auto now = co_await Store().Conversations();
    std::map<std::wstring, ConversationItem ^> known;
    for (Object ^each : self->items)
    {
        auto item = safe_cast<ConversationItem ^>(each);
        known[item->data.id] = item;
    }
    for (auto item : self->m_others)
    {
        known[item->data.id] = item;
    }
    std::vector<ConversationItem ^> wanted, others;
    auto line = self->m_line;
    for (auto &conversation : now)
    {
        if (self->m_hidden.count(conversation.id))
        {
            continue;
        }
        auto item = known[conversation.id];
        auto changed =
            !item || item->data.latest != conversation.latest ||
            item->data.unread != conversation.unread || item->data.muted != conversation.muted ||
            item->data.subject != conversation.subject || item->data.people != conversation.people;
        if (!item)
        {
            item = ref new ConversationItem(conversation);
            item->current = conversation.id == self->m_current;
        }
        item->data = conversation;
        if (!line.empty())
        {
            if (changed)
            {
                co_await item->Refresh();
                changed = false;
            }
            if (!item->latest.line.empty() && item->latest.line != line)
            {
                others.push_back(item);
                continue;
            }
        }
        wanted.push_back(item);
        if (changed)
        {
            //
            // The first ones are on the screen: they should not fill in one by one.
            //
            if (wanted.size() <= 12)
            {
                co_await item->Refresh();
            }
            else
            {
                ::Start(item->Refresh());
            }
        }
    }
    self->m_others = std::move(others);
    for (unsigned i = 0; i < wanted.size(); i++)
    {
        if (i < self->items->Size && self->items->GetAt(i) == wanted[i])
        {
            continue;
        }
        unsigned at;
        if (self->items->IndexOf(wanted[i], &at))
        {
            self->items->RemoveAt(at);
        }
        self->items->InsertAt(i, wanted[i]);
    }
    while (self->items->Size > wanted.size())
    {
        self->items->RemoveAtEnd();
    }
}

void
Inbox::OnChange(Change change,
                std::wstring const &id)
{
    if (change == Change::Lines)
    {
        auto self = this;
        Store().Lines().then(
            [self](std::vector<Line> lines)
            {
                CurrentLines() = lines;
                for (Object ^each : self->items)
                {
                    safe_cast<ConversationItem ^>(each)->Notify({L"LineAttributionText"});
                }
            },
            concurrency::task_continuation_context::use_current());
    }
    if (change == Change::Message)
    {
        for (Object ^each : items)
        {
            auto item = safe_cast<ConversationItem ^>(each);
            if (item->data.latest == id)
            {
                ::Start(item->Refresh());
            }
        }
    }
    if (change != Change::Typing && change != Change::Notice)
    {
        ::Start(Refresh());
    }
    auto listeners = m_listeners;
    m_listeners.clear();
    for (auto &listener : listeners)
    {
        if (listener.owner.Resolve<Object>())
        {
            m_listeners.push_back(listener);
            listener.changed(change, id);
        }
    }
}
} // namespace Microsoft::Apps::Messaging
