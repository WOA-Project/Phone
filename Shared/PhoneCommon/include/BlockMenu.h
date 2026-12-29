/*++

Module Name:

    BlockMenu.h

Abstract:

    One Windows lookup per opening of a call or conversation menu, on the window thread.

--*/

#pragma once
#include <string>

namespace PhoneCommon
{
class BlockMenu
{
  public:
    using Request = unsigned long long;

    Request
    Begin(std::wstring const &recipient = {})
    {
        if (++m_request == 0)
        {
            ++m_request;
        }
        m_recipient = recipient;
        m_state = Pending;
        return m_request;
    }

    bool
    Answer(Request request,
           bool blocked,
           std::wstring const &recipient = {})
    {
        if (m_state != Pending || request != m_request || recipient != m_recipient)
        {
            return false;
        }
        m_state = blocked ? On : Off;
        return true;
    }

    bool
    Known() const
    {
        return m_state == On || m_state == Off;
    }

    bool
    Blocked() const
    {
        return m_state == On;
    }

    void
    Cancel()
    {
        m_state = Closed;
        m_recipient.clear();
    }

    // Launching a confirmation says nothing about the choice the user will make.
    bool
    Take(bool &block,
         std::wstring const &recipient = {})
    {
        if (!Known() || recipient != m_recipient)
        {
            if (Known())
            {
                Cancel();
            }
            return false;
        }
        block = !Blocked();
        Cancel();
        return true;
    }

  private:
    Request m_request = 0;
    std::wstring m_recipient;
    enum { Closed, Pending, On, Off } m_state = Closed;
};
} // namespace PhoneCommon
