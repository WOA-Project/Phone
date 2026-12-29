/*++

Module Name:

    Consent.h

Abstract:

    The phonebook consent procedure in build 19041. The caller serializes
    events and supplies the time, the stored choice and the result of the
    prompt. The model uses synthetic user and device identifiers.

    Approval covers contacts and the user's choice of whether to include
    photos. See BLUETOOTHCONSENT.md.

--*/

#pragma once

#include <cstdint>
#include <type_traits>

namespace phonebook
{
//
// The four values kept by the original per-user device properties.
//
enum class Decision : std::uint8_t
{
    Undecided = 0,
    Approved = 1,
    Declined = 2,
    Unanswered = 3
};

enum class Action
{
    Allow,
    Cancel,
    Dismiss,
    Failed
};

enum class Result
{
    Refused,
    Pending,
    Recording,
    Approved,
    Empty,
    Ignored
};

struct Choice
{
    Decision decision = Decision::Undecided;
    bool photos = false;

    bool WritesPhoto() const noexcept
    {
        return decision == Decision::Approved || decision == Decision::Declined;
    }
};

struct Ticket
{
    std::uint64_t user = 0;
    std::uint64_t device = 0;
    std::uint64_t request = 0;
};

struct Reply
{
    Result result = Result::Ignored;
    bool photos = false;        // Applies only to an approved request.
    Ticket ticket = {};
    Choice choice = {};         // Proposed property values while recording.
    bool save = false;          // Stage once. Only Commit can publish the choice.
};

//
// Keep one instance across successive simulated connections and user changes.
// Deliver completions only to their originating instance. Stop preserves the counter.
//
class Consent final
{
public:
    Consent() = default;
    Consent(const Consent&) = delete;
    Consent& operator=(const Consent&) = delete;

    //
    // Use the choice recorded for this user and device. A new connection
    // supersedes any previous prompt. Only a new prompt needs a listener.
    //
    Reply Begin(
        std::uint64_t user,
        std::uint64_t device,
        std::uint64_t nowMs,
        bool paired,
        bool listener,
        Choice stored = {},
        bool readOk = true) noexcept
    {
        if (m_phase == Phase::Publishing)
        {
            return {};
        }

        m_phase = Phase::Idle;
        m_choice = {};
        m_access = Result::Refused;
        m_claimed = false;

        const bool sameDevice = m_ticket.user == user && m_ticket.device == device;
        if (!sameDevice || !paired || !readOk ||
            stored.decision != Decision::Declined || nowMs < m_last)
        {
            m_refusals = 0;
        }

        if (!user || !device || !paired || !readOk || m_ticket.request == UINT64_MAX)
        {
            return {Result::Refused, false, {}, {}, false};
        }

        m_ticket = {user, device, m_ticket.request + 1};
        m_listener = listener;
        m_start = nowMs;

        const auto elapsed = nowMs >= m_last ? nowMs - m_last : 0;
        m_last = nowMs;

        switch (stored.decision)
        {
        case Decision::Undecided:
            return Prompt();

        case Decision::Approved:
            return Finish(Result::Approved, stored.photos);

        case Decision::Declined:
            //
            // IsAuthorized checks the existing count before testing the interval.
            // Its fourth result is an empty session, never a stored decision.
            //
            if (m_refusals >= 3)
            {
                return Finish(Result::Empty);
            }

            m_refusals = elapsed < 20000 ? m_refusals + 1 : 1;
            return Finish(Result::Refused);

        case Decision::Unanswered:
            //
            // ClientConnection resets an unanswered result before CreateNewSession.
            //
            return Record({});

        default:
            return Finish(Result::Refused);
        }
    }

    Reply Respond(Ticket ticket, std::uint64_t nowMs, Action action, bool photos = false) noexcept
    {
        if (m_phase != Phase::Prompt || !Matches(ticket))
        {
            return {};
        }

        Choice choice;

        switch (action)
        {
        case Action::Allow:
            choice = {Decision::Approved, photos};
            break;

        case Action::Cancel:
            choice.decision = Decision::Declined;
            break;

        case Action::Dismiss:
        case Action::Failed:
            choice.decision = Decision::Unanswered;
            break;

        default:
            return {};
        }

        return Expired(nowMs) ? Finish(Result::Refused) : Record(choice);
    }

    //
    // Stage both values without changing the visible store. Publish them
    // synchronously for the user and device on the ticket. The publisher
    // cannot fail, reenter or queue a write. For an explicit action it
    // writes the photo choice before the decision.
    //
    template <class Publish>
    Reply Commit(
        Ticket ticket,
        std::uint64_t nowMs,
        bool photoStaged,
        bool decisionStaged,
        Publish&& publish) noexcept
    {
        if (m_phase != Phase::Recording || !Matches(ticket))
        {
            return {};
        }

        const Choice choice = m_choice;
        const bool reset = choice.decision == Decision::Undecided;
        if (Expired(nowMs) || !decisionStaged || (choice.WritesPhoto() && !photoStaged) ||
            (reset && m_ticket.request == UINT64_MAX))
        {
            return Finish(Result::Refused);
        }

        const Ticket destination = m_ticket;
        static_assert(noexcept(publish(destination, choice)), "Publishing must not throw");
        static_assert(std::is_void<decltype(publish(destination, choice))>::value,
                      "Complete all fallible work before publishing");

        m_phase = Phase::Publishing;
        publish(destination, choice);
        m_choice = {};

        if (reset)
        {
            //
            // Give the prompt its own ticket so a duplicate reset completion
            // cannot be mistaken for confirmation of a later answer.
            //
            ++m_ticket.request;
            m_start = nowMs;
            return Prompt();
        }

        if (choice.decision == Decision::Approved)
        {
            return Finish(Result::Approved, choice.photos);
        }

        return Finish(Result::Refused);
    }

    Reply Poll(std::uint64_t nowMs) noexcept
    {
        if (m_phase == Phase::Idle || m_phase == Phase::Publishing)
        {
            return {};
        }

        if (Expired(nowMs))
        {
            return Finish(Result::Refused);
        }

        return
        {
            m_phase == Phase::Prompt ? Result::Pending : Result::Recording,
            false,
            m_ticket,
            m_choice,
            false
        };
    }

    Reply Stop() noexcept
    {
        if (m_phase == Phase::Publishing)
        {
            return {};
        }

        m_refusals = 0;
        m_access = Result::Refused;

        return m_phase == Phase::Idle ? Reply{} : Finish(Result::Refused);
    }

private:
    friend class Session;

    //
    // Only the recorded decision authorizes access. The caller can change
    // its copy of Reply. A single connection can claim the decision.
    //
    bool Current(Ticket ticket) const noexcept
    {
        return Matches(ticket) && (m_access == Result::Approved || m_access == Result::Empty);
    }

    bool Claim(Ticket ticket, bool& empty, bool& photos) noexcept
    {
        if (m_claimed || !Current(ticket))
        {
            return false;
        }

        m_claimed = true;
        empty = m_access == Result::Empty;
        photos = !empty && m_photos;

        return true;
    }

    enum class Phase
    {
        Idle,
        Prompt,
        Recording,
        Publishing
    };

    bool Matches(Ticket ticket) const noexcept
    {
        return ticket.user == m_ticket.user &&
               ticket.device == m_ticket.device &&
               ticket.request == m_ticket.request;
    }

    bool Expired(std::uint64_t nowMs) noexcept
    {
        if (nowMs < m_last || nowMs - m_start >= 60000)
        {
            return true;
        }

        m_last = nowMs;
        return false;
    }

    Reply Prompt() noexcept
    {
        if (!m_listener)
        {
            return Finish(Result::Refused);
        }

        m_phase = Phase::Prompt;

        return {Result::Pending, false, m_ticket, {}, false};
    }

    Reply Record(Choice choice) noexcept
    {
        m_phase = Phase::Recording;
        m_choice = choice;

        return {Result::Recording, false, m_ticket, choice, true};
    }

    Reply Finish(Result result, bool photos = false) noexcept
    {
        m_phase = Phase::Idle;
        m_choice = {};
        m_access = result;
        m_photos = photos;

        return {result, photos, m_ticket, {}, false};
    }

    Phase m_phase = Phase::Idle;
    Result m_access = Result::Refused;
    bool m_claimed = false;
    bool m_photos = false;
    Ticket m_ticket = {};
    Choice m_choice = {};
    bool m_listener = false;
    std::uint64_t m_start = 0;
    std::uint64_t m_last = 0;
    unsigned m_refusals = 0;
};
}
