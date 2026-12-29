/*++

Module Name:

    Visibility.h

Abstract:

    Track each call page while it opens, minimizes or waits for the
    closing animation to finish.

--*/

#pragma once

#include <windows.h>

namespace CallWindow
{
enum class ViewAction
{
    None,
    Show,
    Hide,
    Wait
};

//
// A minimized tool window has no taskbar button to restore it. The controller
// owns the strip and chooses whether the full page can be hidden.
//
constexpr bool UseStrip(bool progress, WPARAM command)
{
    const auto action = command & 0xFFF0;
    return progress && (action == SC_MINIMIZE || action == SC_CLOSE);
}

//
// A fading strip keeps its host until XAML reports zero opacity or
// collapses the control. Reopening cancels the wait in the same window.
//
class ViewState
{
public:
    bool Shown() const
    {
        return m_shown;
    }

    bool Waiting() const
    {
        return m_waiting;
    }

    bool CanMinimize() const
    {
        return m_shown && !m_waiting;
    }

    ViewAction Update(bool visible, bool fading)
    {
        if (visible)
        {
            m_waiting = false;

            if (!m_shown)
            {
                m_shown = true;
                return ViewAction::Show;
            }
        }
        else if (m_shown)
        {
            if (!fading)
            {
                m_waiting = false;
                m_shown = false;
                return ViewAction::Hide;
            }

            if (!m_waiting)
            {
                m_waiting = true;
                return ViewAction::Wait;
            }
        }

        return ViewAction::None;
    }

private:
    bool m_shown = false;
    bool m_waiting = false;
};
}
