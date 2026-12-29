/*++

Module Name:

    Prompt.cpp

Abstract:

    Formats the phone book access prompt and matches the response to its
    pending request. The addresses refer to the ARM64 server in build 19041.1.

--*/

#include "Prompt.h"
#include <utility>

namespace phonebook
{
namespace
{
//
// One device label, no injected lines, directional controls or broken UTF-16.
//
bool DeviceLabel(std::wstring_view value) noexcept
{
    bool visible = false;

    for (std::size_t i = 0; i < value.size(); ++i)
    {
        const auto ch = value[i];

        if (ch < 0x20 || (ch >= 0x7f && ch <= 0x9f) || ch == 0x061c ||
            ch == 0x200e || ch == 0x200f || (ch >= 0x2028 && ch <= 0x202e) ||
            (ch >= 0x2066 && ch <= 0x2069))
        {
            return false;
        }

        if (ch >= 0xd800 && ch <= 0xdfff)
        {
            if (ch > 0xdbff || ++i == value.size() || value[i] < 0xdc00 || value[i] > 0xdfff)
            {
                return false;
            }
        }

        if (ch != L' ')
        {
            visible = true;
        }
    }

    return visible;
}

//
// The 19041 template at 66EE0 uses three insertions for the body and
// one for the photo selector. Only scan the original resource. The device
// name is never a format string, XML fragment or activation argument.
//
bool Format(std::wstring& output, std::wstring_view source, unsigned expected, std::wstring_view name)
{
    if (source.empty() || source.find(L'\0') != std::wstring_view::npos)
    {
        return false;
    }

    std::size_t start = 0;

    for (;;)
    {
        const auto pos = source.find(L'%', start);

        if (pos == std::wstring_view::npos)
        {
            break;
        }

        if (!expected || pos + 1 == source.size() || source[pos + 1] != L's')
        {
            return false;
        }

        --expected;
        output.append(source.data() + start, pos - start);
        output.append(name.data(), name.size());
        start = pos + 2;
    }

    output.append(source.data() + start, source.size() - start);
    return expected == 0;
}
}

bool Prompt::Show(const Reply& pending, std::wstring_view deviceName, const PromptStrings& strings)
{
    const auto ticket = pending.ticket;

    if (pending.result != Result::Pending || !ticket.user || !ticket.device || ticket.request <= m_last)
    {
        return false;
    }

    //
    // Invalidate the previous answer before formatting. Keep the old strings
    // alive while reading views that could point into the previous presentation.
    //
    m_ticket = {};
    m_last = ticket.request;

    PromptStrings text;

    if (!DeviceLabel(deviceName) ||
        !Format(text.title, strings.title, 0, deviceName) ||
        !Format(text.body, strings.body, 3, deviceName) ||
        !Format(text.photoTitle, strings.photoTitle, 1, deviceName) ||
        !Format(text.allow, strings.allow, 0, deviceName) ||
        !Format(text.withPhotos, strings.withPhotos, 0, deviceName) ||
        !Format(text.withoutPhotos, strings.withoutPhotos, 0, deviceName) ||
        !Format(text.cancel, strings.cancel, 0, deviceName))
    {
        Stop();
        return false;
    }

    m_text = std::move(text);
    m_ticket = ticket;
    return true;
}

//
// 4E120 recognizes two actions. Only an explicit downloadPics=pbapAllow
// alongside pbapOK enables photos. Omitted or unknown selections stay off.
//
PromptAnswer Prompt::Activate(Ticket ticket, std::wstring_view action,
                              std::wstring_view photoSelection) noexcept
{
    if (action == L"pbapOK")
    {
        return Take(ticket, Action::Allow, photoSelection == L"pbapAllow");
    }

    if (action == L"pbapCancel")
    {
        return Take(ticket, Action::Cancel, false);
    }

    return {};
}

PromptAnswer Prompt::Close(Ticket ticket, Action reason) noexcept
{
    if (reason != Action::Dismiss && reason != Action::Failed)
    {
        return {};
    }

    return Take(ticket, reason, false);
}

//
// Consume only the outstanding request. A delayed dismissal must leave
// a more recent prompt intact.
//
PromptAnswer Prompt::Take(Ticket ticket, Action action, bool photos) noexcept
{
    if (!m_ticket.request || ticket.user != m_ticket.user || ticket.device != m_ticket.device ||
        ticket.request != m_ticket.request)
    {
        return {};
    }

    Stop();
    return {true, ticket, action, photos};
}

void Prompt::Stop() noexcept
{
    m_ticket = {};
    m_text = {};
}
}
