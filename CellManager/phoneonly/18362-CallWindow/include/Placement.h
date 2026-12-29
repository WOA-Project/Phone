/*++

Module Name:

    Placement.h

Abstract:

    Position the four Phone call pages in physical screen coordinates.

--*/

#pragma once

#include <windows.h>

namespace CallWindow
{
//
// The first measurement needs the full column height and the DPI of
// the target monitor, which may differ from the current monitor.
//
RECT Place(HWND window, int view, UINT *targetDpi);

//
// The same layout calculation runs on stand-in monitor rectangles in tests.
//
class Screens
{
public:
    explicit Screens(RECT primary) :
        m_primary(primary)
    {
    }

    void Consider(RECT candidate);
    RECT Target(int view) const;
    RECT Layout(int view, UINT dpi, double measuredDip) const;

    static RECT FitHeight(RECT bounds, UINT dpi, double measuredDip);

private:
    RECT m_primary;
    RECT m_neighbor = {};
    long long m_distance = -1;
    bool m_beside = false;
};
}
