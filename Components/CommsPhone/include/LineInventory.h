/*++

Module Name:

    LineInventory.h

Abstract:

    Track the line watcher and its asynchronous reads. Tile settings
    require a complete enumeration and the latest result for each line.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <vector>

namespace CallsApp
{

class LineInventory
{
  public:
    using Ticket = unsigned long long;

    //
    // Watcher notifications arrive off the window thread. Count each
    // one before posting it. Everything else runs on the window thread.
    //
    void
    Queued()
    {
        ++m_queued;
    }

    void
    Dispatched()
    {
        --m_queued;
    }

    void
    EnumerationCompleted()
    {
        m_enumerated = true;
    }

    void
    Stopped()
    {
        m_stopped = true;
    }

    Ticket
    Begin(GUID const &id,
          bool fromWatcher)
    {
        auto entry = Find(id);
        if (entry == m_entries.end())
        {
            m_entries.push_back({id, ++m_ticket, fromWatcher, false, false});
            return m_ticket;
        }

        //
        // A delayed default-line lookup must never displace a watcher
        // read or turn an incomplete enumeration into a complete one.
        //
        if (!fromWatcher && !entry->failed)
        {
            return 0;
        }

        entry->ticket = ++m_ticket;
        entry->announced = fromWatcher;
        entry->ready = false;
        entry->failed = false;
        return m_ticket;
    }

    bool
    Current(GUID const &id,
            Ticket ticket) const
    {
        auto entry = Find(id);
        return entry != m_entries.end() && entry->ticket == ticket;
    }

    void
    Failed(GUID const &id,
           Ticket ticket)
    {
        auto entry = Find(id);
        if (entry != m_entries.end() && entry->ticket == ticket)
        {
            entry->ready = false;
            entry->failed = true;
        }
    }

    void
    Finish(GUID const &id,
           Ticket ticket,
           bool classified)
    {
        auto entry = Find(id);
        if (entry != m_entries.end() && entry->ticket == ticket)
        {
            entry->ready = classified;
        }
    }

    void
    Remove(GUID const &id)
    {
        auto entry = Find(id);
        if (entry != m_entries.end())
        {
            m_entries.erase(entry);
        }
    }

    template <typename LineType>
    bool
    Stable(std::vector<LineType> const &lines) const
    {
        if (!m_enumerated || m_stopped || m_queued.load() || lines.size() != m_entries.size())
        {
            return false;
        }

        for (auto const &entry : m_entries)
        {
            if (!entry.announced || !entry.ready)
            {
                return false;
            }

            auto matches = [&entry](LineType const &line) { return IsEqualGUID(entry.id, line.id); };
            if (std::find_if(lines.begin(), lines.end(), matches) == lines.end())
            {
                return false;
            }
        }

        //
        // These are the two slots supported by the original tile map.
        // An unavailable slot index must not clear an existing assignment.
        //
        GUID empty{};
        bool occupied[2]{};

        for (auto const &line : lines)
        {
            if (!line.cellular)
            {
                continue;
            }

            if (IsEqualGUID(line.id, empty) || line.slot < 0 || line.slot > 1 || occupied[line.slot])
            {
                return false;
            }

            occupied[line.slot] = true;
        }

        return occupied[0] || occupied[1];
    }

  private:
    struct Entry
    {
        GUID id;
        Ticket ticket;
        bool announced;
        bool ready;
        bool failed;
    };

    std::vector<Entry>::iterator
    Find(GUID const &id)
    {
        return std::find_if(m_entries.begin(), m_entries.end(),
                            [&id](Entry const &entry) { return IsEqualGUID(id, entry.id); });
    }

    std::vector<Entry>::const_iterator
    Find(GUID const &id) const
    {
        return std::find_if(m_entries.begin(), m_entries.end(),
                            [&id](Entry const &entry) { return IsEqualGUID(id, entry.id); });
    }

    std::atomic<unsigned> m_queued{0};
    std::vector<Entry> m_entries;
    Ticket m_ticket = 0;
    bool m_enumerated = false;
    bool m_stopped = false;
};

} // namespace CallsApp
