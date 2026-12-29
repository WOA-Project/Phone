/*++

Module Name:

    KeyActivation.h

Abstract:

    Track pointer input so a native tap or hold and the Click from the same
    gesture cannot activate a dial pad key twice.

--*/

#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace CallWindow
{
//
// A Click can arrive before or after PointerCaptureLost. Retire the pointer
// on the dispatcher once the routed input has finished.
//
class KeyActivation
{
public:
    using Ticket = uint64_t;

    void Press(uint32_t pointer)
    {
        Retire(Find(pointer));
        m_pointers.push_back({pointer, ++m_sequence});
    }

    Ticket Find(uint32_t pointer) const
    {
        for (auto const& contact : m_pointers)
        {
            if (contact.pointer == pointer)
            {
                return contact.id;
            }
        }

        return 0;
    }

    void Retire(Ticket id)
    {
        auto stale = [id](Contact const& c)
        {
            return c.id == id;
        };

        m_pointers.erase(std::remove_if(m_pointers.begin(), m_pointers.end(), stale), m_pointers.end());
    }

    bool Accept(std::wstring_view label) const
    {
        return m_pointers.empty() && label.size() == 1 &&
               ((label[0] >= L'0' && label[0] <= L'9') || label[0] == L'#' || label[0] == L'*');
    }

private:
    struct Contact
    {
        uint32_t pointer;
        Ticket id;
    };

    Ticket m_sequence = 0;
    std::vector<Contact> m_pointers;
};
}
