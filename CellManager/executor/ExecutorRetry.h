/*++

Module Name:

    ExecutorRetry.h

Abstract:

    Defer another check of a published phone modem while the network
    interface or its filter is still starting. Only the executor thread
    reads and writes this state.

Environment:

    User mode, CellManager

--*/

#pragma once

class ExecutorRetry
{
public:
    void Reset()
    {
        m_due = 0;
        m_delay = 0;
    }

    void Defer()
    {
        //
        // A non-phone adapter can stay on the list indefinitely. Do not
        // open the filter every second for the lifetime of the service.
        //
        if (m_delay == 0)
        {
            m_delay = 1000;
        }
        else
        {
            m_delay = (m_delay < 15000) ? 2 * m_delay : 30000;
        }

        m_due = GetTickCount64() + m_delay;
    }

    DWORD Remaining() const
    {
        const ULONGLONG now = GetTickCount64();

        return (now < m_due) ? static_cast<DWORD>(m_due - now) : 0;
    }

private:
    ULONGLONG m_due = 0;
    DWORD m_delay = 0;
};
