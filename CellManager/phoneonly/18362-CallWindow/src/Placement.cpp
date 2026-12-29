/*++

Module Name:

    Placement.cpp

Abstract:

    Select the nearest display beside the primary. A single wide display
    has eight columns. On a folded phone both sets of four share the screen.

--*/

#include "Placement.h"
#include <shellscalingapi.h>
#include <algorithm>
#include <cmath>

namespace CallWindow
{
namespace
{
enum View
{
    Incoming = 1,
    Minimized = 4,
    Progress = 7,
    VideoIncoming = 9
};

BOOL CALLBACK AddMonitor(HMONITOR, HDC, LPRECT area, LPARAM context)
{
    reinterpret_cast<Screens *>(context)->Consider(*area);
    return TRUE;
}

long long Gap(LONG start, LONG end, LONG otherStart, LONG otherEnd)
{
    if (otherStart > end)
    {
        return static_cast<long long>(otherStart) - end;
    }

    return start > otherEnd ? static_cast<long long>(start) - otherEnd : 0;
}
}

//
// Prefer a monitor beside the primary. Use the nearest remaining
// display if none of them sits to the left or right.
//
void Screens::Consider(RECT candidate)
{
    if (candidate.left >= candidate.right || candidate.top >= candidate.bottom ||
        (candidate.left == m_primary.left && candidate.top == m_primary.top &&
         candidate.right == m_primary.right && candidate.bottom == m_primary.bottom))
    {
        return;
    }

    const bool beside = candidate.left >= m_primary.right || candidate.right <= m_primary.left;
    const auto distance = Gap(m_primary.left, m_primary.right, candidate.left, candidate.right) +
                          Gap(m_primary.top, m_primary.bottom, candidate.top, candidate.bottom);

    if (m_distance < 0 || (beside && !m_beside) || (beside == m_beside && distance < m_distance))
    {
        m_neighbor = candidate;
        m_beside = beside;
        m_distance = distance;
    }
}

RECT Screens::Target(int view) const
{
    if (view != Incoming && view != VideoIncoming && view != Progress && view != Minimized)
    {
        return {};
    }

    const bool left = view == VideoIncoming || view == Minimized;
    const bool neighborOnLeft = m_neighbor.left < m_primary.left ||
                                (m_neighbor.left == m_primary.left && m_neighbor.top < m_primary.top);

    return m_distance >= 0 && left == neighborOnLeft ? m_neighbor : m_primary;
}

RECT Screens::Layout(int view, UINT dpi, double measuredDip) const
{
    const RECT screen = Target(view);
    const long long width = static_cast<long long>(screen.right) - screen.left;
    const long long height = static_cast<long long>(screen.bottom) - screen.top;
    if (width <= 0 || height <= 0 || !dpi)
    {
        return {};
    }

    RECT result = screen;
    if (view != Minimized)
    {
        //
        // Both incoming pages use four columns. The progress page occupies
        // the last three columns of the right display.
        //
        const int columns = m_distance < 0 && width > height ? 8 : 4;
        const int start = (view == Progress ? 5 : view == Incoming ? 4 : 0) % columns;
        const int span = view == Progress ? 3 : 4;
        const auto boundary = [width, columns](int index)
        {
            return (width * index + columns / 2) / columns;
        };

        result.left = static_cast<LONG>(screen.left + boundary(start));
        result.right = static_cast<LONG>(screen.left + boundary(start + span));
    }

    if (view != Progress && measuredDip > 0)
    {
        return FitHeight(result, dpi, measuredDip);
    }

    return result;
}

//
// Retain fractional DIPs until the final pixel conversion. The only limit
// on a banner or the minimized strip is the space on its display.
//
RECT Screens::FitHeight(RECT bounds, UINT dpi, double measuredDip)
{
    if (!std::isfinite(measuredDip) || measuredDip <= 0 || !dpi)
    {
        bounds.bottom = bounds.top;
        return bounds;
    }

    const double pixels = std::ceil(measuredDip * dpi / 96.0);
    const double available = static_cast<double>(bounds.bottom) - bounds.top;
    if (pixels < available)
    {
        bounds.bottom = static_cast<LONG>(bounds.top + pixels);
    }

    return bounds;
}

RECT Place(HWND window, int view, UINT *targetDpi)
{
    MONITORINFO primary = {};
    primary.cbSize = sizeof(primary);
    if (!GetMonitorInfoW(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &primary))
    {
        return {};
    }

    Screens screens(primary.rcMonitor);
    EnumDisplayMonitors(nullptr, nullptr, AddMonitor, reinterpret_cast<LPARAM>(&screens));

    const RECT target = screens.Target(view);
    const HMONITOR display = MonitorFromRect(&target, MONITOR_DEFAULTTONEAREST);
    UINT dpi = 0;
    if (window && display == MonitorFromWindow(window, MONITOR_DEFAULTTONULL))
    {
        dpi = GetDpiForWindow(window);
    }

    //
    // At first placement the window can still be on a monitor with a
    // different scale. Use the target monitor's DPI in that case.
    //
    if (!dpi)
    {
        UINT vertical = 0;
        if (FAILED(GetDpiForMonitor(display, MDT_EFFECTIVE_DPI, &dpi, &vertical)) || !dpi)
        {
            dpi = GetDpiForSystem();
        }
    }

    *targetDpi = dpi;
    return screens.Layout(view, dpi, 0);
}
}
