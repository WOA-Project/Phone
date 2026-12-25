/*++

Module Name:

    Simulate.cpp

Abstract:

    Test only: a Windows that looks different, for this process alone.

Environment:

    User mode, ARM64

--*/

#include "Simulate.h"
#include "Compat.h"
#include <cstring>

namespace
{

/*++

Routine Description:

    The black high contrast theme.

--*/

BOOL WINAPI
GetParameters(UINT action,
              UINT size,
              PVOID data,
              UINT flags)
{
    static wchar_t name[] = L"High Contrast Black";
    const BOOL done = SystemParametersInfoW(action, size, data, flags);
    if (action == SPI_GETHIGHCONTRAST && done)
    {
        auto contrast = static_cast<HIGHCONTRASTW *>(data);
        contrast->dwFlags |= HCF_HIGHCONTRASTON;
        contrast->lpszDefaultScheme = name;
    }
    return done;
}

DWORD WINAPI
GetColor(int index)
{
    switch (index)
    {
    case COLOR_WINDOW:
    case COLOR_BTNFACE:
    case COLOR_BACKGROUND:
    case COLOR_HIGHLIGHTTEXT:
        return RGB(0, 0, 0);
    case COLOR_HIGHLIGHT:
        return RGB(26, 235, 255);
    case COLOR_HOTLIGHT:
        return RGB(255, 255, 0);
    case COLOR_GRAYTEXT:
        return RGB(63, 242, 63);
    default:
        return RGB(255, 255, 255);
    }
}
} // namespace

void
Simulate(const wchar_t *looks)
{
    if (wcsstr(looks, L"small"))
    {
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_UNAWARE);
    }
    if (!wcsstr(looks, L"contrast"))
    {
        return;
    }
    HMODULE xaml = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!xaml)
    {
        return;
    }
    //
    // XAML loads these two late.
    //
    PatchLateImport(xaml, "SystemParametersInfoW", &GetParameters);
    PatchLateImport(xaml, "GetSysColor", &GetColor);
}
