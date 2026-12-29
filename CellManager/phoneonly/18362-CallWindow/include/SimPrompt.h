/*++

Module Name:

    SimPrompt.h

Abstract:

    Select the original SimSecUX page and ask once for each observed
    SIM lock, including the first sign-in.

--*/

#pragma once

#include <windows.h>
#include <mbnapi.h>
#include <string>
#include <utility>
#include <vector>

namespace SimPrompt
{
//
// The tokens understood by SimSecUX 18362. An unsupported state has no page.
//
inline const wchar_t *PageArguments(MBN_PIN_INFO const& pin)
{
    if (pin.pinType == MBN_PIN_TYPE_PIN1 && pin.pinState == MBN_PIN_STATE_ENTER)
    {
        return L"WwanPinTypePin1;WwanPinOperationEnter";
    }

    if (pin.pinType == MBN_PIN_TYPE_PIN1 && pin.pinState == MBN_PIN_STATE_UNBLOCK)
    {
        return L"WwanPinTypePuk1";
    }

    if (pin.pinType == MBN_PIN_TYPE_NETWORK_PIN && pin.pinState == MBN_PIN_STATE_ENTER)
    {
        return L"WwanPinTypeNetworkPin;WwanPinOperationEnter";
    }

    return nullptr;
}

struct Reply
{
    Reply(std::wstring id,
          ULONG request,
          const MBN_PIN_INFO& pin,
          HRESULT status) :
        InterfaceId(std::move(id)),
        Request(request),
        Failed(FAILED(status)),
        Arguments(Failed ? nullptr : PageArguments(pin))
    {
    }

    std::wstring InterfaceId;
    ULONG Request;
    bool Failed;
    const wchar_t *Arguments;
};

class Watcher
{
public:
    //
    // The worker takes the replies before checking the current lock. A
    // completion delivered inside GetPinState waits for the next pass.
    //
    template <class Find, class Query, class Open>
    void Update(const std::wstring& locked,
                const std::vector<Reply>& replies,
                Find find,
                Query query,
                Open open)
    {
        if (locked != m_interface)
        {
            m_interface = locked;
            m_state = State::Idle;
        }

        if (locked.empty() || m_state == State::Asked)
        {
            return;
        }

        if (m_state == State::Idle)
        {
            //
            // Registration can finish after the logon task. Wait for the
            // package before asking so a later install gets a fresh answer.
            //
            m_app = find(L"SimSecUX");
            if (!m_app.empty() && query(m_request))
            {
                m_state = State::Pending;
            }
            return;
        }

        for (auto const& reply : replies)
        {
            if (reply.Request == m_request && reply.InterfaceId == m_interface)
            {
                //
                // Retry a failed query or activation on the next wake. A
                // successful answer with no supported page is final for
                // this lock.
                //
                m_state = State::Asked;
                if (reply.Failed || (reply.Arguments && !open(m_app, reply.Arguments)))
                {
                    m_state = State::Idle;
                }
                return;
            }
        }
    }

private:
    enum class State
    {
        Idle,
        Pending,
        Asked
    };

    State m_state = State::Idle;
    std::wstring m_interface, m_app;
    ULONG m_request = 0;
};
}
