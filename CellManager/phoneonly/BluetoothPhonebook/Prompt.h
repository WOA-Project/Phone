/*++

Module Name:

    Prompt.h

Abstract:

    The signed-in user's choice of phone book access for one device.
    The caller supplies the device name and displays the prompt.

--*/

#pragma once

#include "Consent.h"
#include <string>
#include <string_view>

namespace phonebook
{
//
// Original string IDs 143 through 149, in order.
//
struct PromptStrings
{
    std::wstring title,
                 body,
                 photoTitle,
                 allow,
                 withPhotos,
                 withoutPhotos,
                 cancel;
};

struct PromptAnswer
{
    bool answered = false;
    Ticket ticket{};
    Action action = Action::Failed;
    bool photos = false;
};

//
// Keep one prompt with one long-lived Consent. Serialize all callbacks. An
// answer is input to Consent::Respond, never itself an authorization.
//
class Prompt final
{
public:
    Prompt() = default;
    Prompt(const Prompt&) = delete;
    Prompt& operator=(const Prompt&) = delete;

    static constexpr std::wstring_view DefaultPhotos{L"pbapDisallow", 12};

    //
    // Pass the pending reply and the name resolved for its device. Text is
    // plain display data, valid until the prompt closes or is replaced.
    //
    bool Show(const Reply& pending, std::wstring_view deviceName, const PromptStrings& strings);

    const PromptStrings *Text() const noexcept
    {
        return m_ticket.request ? &m_text : nullptr;
    }

    PromptAnswer Activate(Ticket ticket, std::wstring_view action,
                          std::wstring_view photoSelection = {}) noexcept;
    PromptAnswer Close(Ticket ticket, Action reason = Action::Dismiss) noexcept;
    void Stop() noexcept;

private:
    PromptAnswer Take(Ticket ticket, Action action, bool photos) noexcept;

    Ticket m_ticket{};
    std::uint64_t m_last = 0;
    PromptStrings m_text{};
};
}
