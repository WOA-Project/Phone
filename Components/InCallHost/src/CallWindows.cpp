/*++

Module Name:

    CallWindows.cpp

Abstract:

    The windows of a call: the incoming call, the call itself, and the small one at the top of
    the display. They have the places and sizes of Andromeda.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "Host.h"
#include "Input.h"
#include "Prompt.h"

namespace
{
//
// What the original shell tells the call view when something covers it. Only the covered part
// matters, at slot 8. If there is one, the call view goes and the small one comes.
//
struct Occlusion : implements<Occlusion, ::IInspectable>
{
    virtual HRESULT __stdcall
    Slot6(void *)
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    Slot7(void *)
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    get_Covered(Windows::Foundation::Rect *covered)
    {
        *covered = {0, 0, 1, 1};
        return S_OK;
    }
};

//
// Of the original. The storyboards of a page, which it makes and plays itself.
//
enum Transition
{
    None = 0,
    IncomingFromRight = 1,
    IncomingFromLeft,
    IncomingToRight,
    IncomingToLeft,
    IncomingFade,
    CallNew,
    CallExpand,
    CallMinimize,
    CallEnded,
    BarFadeIn = 11,
    BarFadeOut
};

struct __declspec(uuid("70eba616-2abb-3fd0-88eb-536a9bd36d0e")) ViewTransitioner : ::IInspectable
{
    virtual HRESULT __stdcall
    GetVisibleAnimation(CallingView view,
                        boolean animate,
                        Transition *transition) = 0;
    virtual HRESULT __stdcall
    GetCollapsedAnimation(CallingView view,
                          boolean animate,
                          Transition *transition) = 0;
    virtual HRESULT __stdcall
    OnCallEnded() = 0;
    virtual HRESULT __stdcall
    OnNewCall() = 0;
};

//
// Of Windows.UI.Xaml.dll. Not public, but the same since Windows 10.
//
struct __declspec(uuid("06636c29-5a17-458d-8ea2-2422d997a922")) WindowPrivate : ::IInspectable
{
    virtual HRESULT __stdcall
    get_TransparentBackground(boolean *value) = 0;
    virtual HRESULT __stdcall
    put_TransparentBackground(boolean value) = 0;
};

struct __declspec(uuid("564a0f02-9a37-35cb-afe3-bb47e34192cf")) AnimationPlayer : ::IInspectable
{
    virtual HRESULT __stdcall
    SetTransitioner(ViewTransitioner *transitioner) = 0;
};

//
// The choice of the original shell.
//
struct Transitioner : implements<Transitioner, ViewTransitioner>
{
    HRESULT __stdcall
    GetVisibleAnimation(CallingView view,
                        boolean animate,
                        Transition *transition) override
    {
        *transition = None;
        if (!animate)
        {
            return S_OK;
        }
        if (IsIncoming(view))
        {
            *transition = IsOnLeft(view) ? IncomingFromLeft : IncomingFromRight;
        }
        else if (view == CallingView::CallProgressFull)
        {
            *transition = m_newCall ? CallNew : CallExpand;
            m_newCall = false;
        }
        else
        {
            m_newCall = false;
            *transition = BarFadeIn;
        }
        return S_OK;
    }

    HRESULT __stdcall
    GetCollapsedAnimation(CallingView view,
                          boolean animate,
                          Transition *transition) override
    {
        *transition = None;
        if (!animate)
        {
            return S_OK;
        }
        if (IsIncoming(view))
        {
            const Transition slide = IsOnLeft(view) ? IncomingToLeft : IncomingToRight;
            *transition = m_newCall ? IncomingFade : slide;
        }
        else if (view == CallingView::CallProgressFull)
        {
            *transition = m_callEnded ? CallEnded : CallMinimize;
            m_callEnded = false;
        }
        else
        {
            m_callEnded = false;
            *transition = BarFadeOut;
        }
        return S_OK;
    }

    HRESULT __stdcall
    OnCallEnded() override
    {
        m_callEnded = true;
        return S_OK;
    }

    HRESULT __stdcall
    OnNewCall() override
    {
        m_newCall = true;
        return S_OK;
    }

  private:
    static bool
    IsIncoming(CallingView view)
    {
        return view == CallingView::IncomingCallAnswerable ||
               view == CallingView::VideoIncomingCallAnswerable;
    }

    static bool
    IsOnLeft(CallingView view)
    {
        return view == CallingView::VideoIncomingCallAnswerable;
    }

    bool m_newCall = false, m_callEnded = false;
};

void
HideCallView()
{
    try
    {
        //
        // The handler takes the parameter for what it is, without asking for an interface.
        //
        auto occlusion = make_self<Occlusion>();
        Object parameter{nullptr};
        copy_from_abi(parameter, static_cast<::IInspectable *>(occlusion.get()));
        Get(g_coordinator, L"CallingShellCoordinator", L"OnCallProgressOcclusionChanged")
            .as<Input::ICommand>()
            .Execute(parameter);
    }
    catch (hresult_error const &e)
    {
        Log(std::wstring(L"hide failed: ") + e.message().c_str());
    }
}

/*++

Routine Description:

    The incoming call shows more or less, depending on what can be done with it.

--*/

int
ContentHeight(Page &page,
              float width)
{
    auto grid = page.Source.Content().as<Controls::Grid>();
    auto content = grid.Children().GetAt(0);
    content.Measure({width, std::numeric_limits<float>::infinity()});
    const int height = static_cast<int>(ceil(content.DesiredSize().Height));
    grid.InvalidateMeasure();
    return height > 10 ? min(height, page.Height) : page.Height;
}

/*++

Routine Description:

    For the test: everything on the page, with its size.

--*/

void
LogTree(DependencyObject const &object,
        int depth)
{
    if (auto element = object.try_as<FrameworkElement>())
    {
        const std::wstring type(get_class_name(element));
        WCHAR text[300];
        swprintf_s(text, L"tree %*s%.60s %.40s %.0fx%.0f%s opacity %.1f", depth, L"",
                   type.c_str() + type.rfind(L'.') + 1, element.Name().c_str(),
                   element.ActualWidth(), element.ActualHeight(),
                   element.Visibility() == Visibility::Visible ? L"" : L" hidden",
                   element.Opacity());
        auto block = element.try_as<Controls::TextBlock>();
        Log(block ? std::wstring(text) + L" [" + block.Text().c_str() + L"] trimming " +
                        std::to_wstring(static_cast<int>(block.TextTrimming())) + L" wrapping " +
                        std::to_wstring(static_cast<int>(block.TextWrapping()))
                  : text);
        if (element.Visibility() != Visibility::Visible)
        {
            return;
        }
    }
    for (int i = 0; i < Media::VisualTreeHelper::GetChildrenCount(object); i++)
    {
        LogTree(Media::VisualTreeHelper::GetChild(object, i), depth + 1);
    }
}

//
// The bar of a call lies along the top edge of the display. Like the taskbar it keeps its strip
// free of maximised windows, whose title bars it would cover. If something else has that edge
// already, those windows are out of the way and the bar lies over it.
//
const UINT WM_APPBAR = WM_APP + 2, WM_FOLLOW = WM_APP + 3;

const UINT_PTR TIMER_GONE = 1;

bool g_isBar;

RECT g_strip; // empty: none

/*++

Routine Description:

    The place of a page in the columns. The call has the full height, over the taskbar as well. The
    incoming call hangs down from the top edge, as far as it has something to show.

--*/

void
MoveToColumns(Page &page)
{
    const int minimumWidth = 360, columnsOfScreen = 4;
    const Screens screens = FindScreens();
    const RECT screen = (page.Column < columnsOfScreen ? screens.Left : screens.Right).rcMonitor;
    const int columns = screens.Both && !screens.Two ? 2 * columnsOfScreen : columnsOfScreen,
              column = page.Column % columns, all = screen.right - screen.left;
    RECT place = screen;
    place.left = screen.left + MulDiv(all, column, columns);
    place.right = screen.left + MulDiv(all, column + page.ColumnSpan, columns);
    //
    // Two displays can differ in scale. Only once the window is on one is its scale known.
    //
    if (MonitorFromWindow(page.Window, MONITOR_DEFAULTTONULL) !=
        MonitorFromRect(&place, MONITOR_DEFAULTTONEAREST))
    {
        SetWindowPos(page.Window, nullptr, place.left, place.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    const UINT dpi = GetDpiForWindow(page.Window);
    //
    // On a small display three columns are too narrow for the buttons.
    //
    const int minimum = min(MulDiv(minimumWidth, dpi, 96), all);
    place.left = min(place.left, place.right - minimum);
    if (!page.Main && page.Visible)
    {
        const double scale = dpi / 96.0;
        page.Height = static_cast<int>((place.bottom - place.top) / scale);
        const int height = ContentHeight(
            page, static_cast<float>((place.right - place.left) / scale));
        place.bottom = min(place.bottom, place.top + static_cast<LONG>(ceil(height * scale)));
    }
    SetWindowPos(page.Window, nullptr, place.left, place.top, place.right - place.left,
                 place.bottom - place.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void
MoveBar(Page &page)
{
    RECT place = FindScreens().Left.rcMonitor;
    SetWindowPos(page.Window, nullptr, place.left, place.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    const UINT dpi = GetDpiForWindow(page.Window);
    place.bottom =
        place.top +
        (page.Visible
             ? static_cast<int>(
                   ceil(ContentHeight(page, (place.right - place.left) * 96.0f / dpi) * dpi / 96.0))
             : 1);
    if (page.Visible)
    {
        Reserve(page.Window, &place);
    }
    SetWindowPos(page.Window, nullptr, place.left, place.top, place.right - place.left,
                 place.bottom - place.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void
Move(Page &page)
{
    if (page.Where == Top)
    {
        MoveBar(page);
        return;
    }
    if (page.Where == Columns)
    {
        MoveToColumns(page);
        return;
    }
    const UINT dpi = GetDpiForWindow(page.Window);
    MONITORINFO monitor = {sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(page.Window, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const RECT &area = monitor.rcWork;
    const int gap = MulDiv(12, dpi, 96);
    RECT frame = {0, 0, MulDiv(page.Width, dpi, 96),
                  MulDiv(page.Where == Center || !page.Visible
                             ? page.Height
                             : ContentHeight(page, static_cast<float>(page.Width)),
                         dpi, 96)};
    AdjustWindowRectExForDpi(&frame, GetWindowLongW(page.Window, GWL_STYLE), FALSE,
                             GetWindowLongW(page.Window, GWL_EXSTYLE), dpi);
    const int width = min(frame.right - frame.left, area.right - area.left),
              height = min(frame.bottom - frame.top, area.bottom - area.top);
    const int x = page.Where == BottomRight ? max(area.left, area.right - width - gap)
                                            : (area.left + area.right - width) / 2;
    const int y = page.Where == BottomRight ? max(area.top, area.bottom - height - gap)
                                            : (area.top + area.bottom - height) / 2;
    SetWindowPos(page.Window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

/*++

Routine Description:

    Shows the window of a page and hides it again. The pages of the phone bring their own animations,
    and are only gone once these are through.

--*/

void
Follow(Page &page,
       bool gone = false)
{
    const auto content = page.Source.Content().as<Controls::Grid>().Children().GetAt(0);
    const bool visible =
        page.Hides
            ? content.Visibility() == Visibility::Visible
            : unbox_value_or<bool>(Get(page.Model, (std::wstring(page.Type) + L"ViewModel").c_str(),
                                       L"IsViewVisible"),
                                   false);
    //
    // The bar only fades, and the window has to stay up until that is over. The other pages collapse for
    // a moment before the animation makes them visible again.
    //
    KillTimer(page.Window, TIMER_GONE);
    if (page.Visible && !visible && !gone && !g_desktop && (page.Hides || content.Opacity() > 0))
    {
        const UINT longestFade = 500, moment = 80;
        SetTimer(page.Window, TIMER_GONE, page.Hides ? moment : longestFade, nullptr);
        return;
    }
    if (visible == page.Visible)
    {
        return;
    }
    page.Visible = visible;
    Log(std::wstring(L"view ") + page.Type + (visible ? L" 1" : L" 0"));
    if (!visible)
    {
        ShowWindow(page.Window, SW_HIDE);
        if (page.Where == Top)
        {
            Reserve(page.Window, nullptr);
        }
        return;
    }
    if (!page.Hides)
    {
        content.Visibility(Visibility::Visible);
    }
    Move(page);
    //
    // An incoming call must not take the keyboard from what the user is doing.
    //
    ShowWindow(page.Window, page.Main && !g_test ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
    if (page.Main && !g_test)
    {
        SetForegroundWindow(page.Window);
    }
}

/*++

Routine Description:

    On the phone the call goes to the bar when an app comes over it, or with the way home. The taskbar,
    the desktop and what opens from the corner of the display are none of that.

--*/

void CALLBACK
OnForeground(HWINEVENTHOOK,
             DWORD,
             HWND window,
             LONG object,
             LONG,
             DWORD,
             DWORD)
{
    if (object != OBJID_WINDOW || !window)
    {
        return;
    }
    WCHAR name[64] = {};
    GetClassNameW(window, name, ARRAYSIZE(name));
    for (const WCHAR *shell :
         {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Progman", L"WorkerW", L"ControlCenterWindow",
          L"TopLevelWindowForOverflowXamlIsland", L"ForegroundStaging", L"XamlExplorerHostIslandWindow"})
    {
        if (!wcscmp(name, shell))
        {
            return;
        }
    }
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId() || IsIconic(window))
    {
        return;
    }
    for (Page &page : g_pages)
    {
        RECT call, app, both;
        if (page.Main && page.Visible && GetWindowRect(page.Window, &call) &&
            SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &app, sizeof(app))) &&
            IntersectRect(&both, &call, &app))
        {
            HideCallView();
        }
    }
}

/*++

Routine Description:

    The handle at the bottom of the call was the place to swipe up from. The gesture belonged to the
    shell. With a mouse a click does it too.

--*/

void
WireHandle(UIElement const &content)
{
    const auto handle =
        content.as<FrameworkElement>().FindName(L"ExpandedCallProgressGripper").try_as<Controls::Panel>();
    if (!handle)
    {
        return;
    }
    handle.Background(Media::SolidColorBrush(Windows::UI::Colors::Transparent())); // to be hit
    handle.ManipulationMode(Input::ManipulationModes::TranslateY);
    handle.ManipulationCompleted(
        [](auto &&, Input::ManipulationCompletedRoutedEventArgs const &e)
        {
            const float swipe = 24;
            if (e.Cumulative().Translation.Y < -swipe)
            {
                HideCallView();
            }
        });
    handle.Tapped([](auto &&, auto &&) { HideCallView(); });
}

void
SetFrameColor(HWND window,
              ElementTheme theme)
{
    const BOOL dark = theme == ElementTheme::Dark;
    DwmSetWindowAttribute(window, 20, &dark, sizeof(dark)); // DWMWA_USE_IMMERSIVE_DARK_MODE
    SetClassLongPtrW(window, GCLP_HBRBACKGROUND,
                     reinterpret_cast<LONG_PTR>(GetStockObject(dark ? BLACK_BRUSH : WHITE_BRUSH)));
}

//
// The display
// With the call view up, the display goes off while something is close to the phone, as at an ear.
//
Windows::Devices::Sensors::ProximitySensorDisplayOnOffController g_nearControl{nullptr};

fire_and_forget
WatchProximity(bool on)
{
    static bool wanted;
    wanted = on;
    Log(std::wstring(L"display ") + (on ? L"1" : L"0"));
    if (!on)
    {
        if (g_nearControl)
        {
            g_nearControl.Close();
        }
        g_nearControl = nullptr;
        co_return;
    }
    try
    {
        using namespace Windows::Devices;
        apartment_context thread;
        auto found = co_await Enumeration::DeviceInformation::FindAllAsync(
            Sensors::ProximitySensor::GetDeviceSelector());
        co_await thread;
        if (!wanted || g_nearControl || !found.Size())
        {
            co_return;
        }
        auto sensor = Sensors::ProximitySensor::FromId(found.GetAt(0).Id());
        if (sensor)
        {
            g_nearControl = sensor.CreateDisplayOnOffController();
        }
    }
    catch (hresult_error const &)
    {
    } // no sensor, or not allowed: the display stays on
}

} // namespace

Screens
FindScreens()
{
    std::vector<MONITORINFO> displays;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM list) -> BOOL
        {
            MONITORINFO info = {sizeof(info)};
            if (GetMonitorInfoW(monitor, &info))
            {
                reinterpret_cast<std::vector<MONITORINFO> *>(list)->push_back(info);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&displays));

    Screens screens = {{sizeof(MONITORINFO)}, {sizeof(MONITORINFO)}};
    GetMonitorInfoW(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &screens.Left);
    screens.Right = screens.Left;
    RECT primary = screens.Left.rcMonitor;
    if (g_test && g_looks.find(L"displays") != g_looks.npos)
    {
        //
        // A small one on the left of the main one, and lower.
        //
        MONITORINFO second = screens.Left;
        second.rcMonitor.right = primary.left += (primary.right - primary.left) / 3;
        second.rcMonitor.top += (primary.bottom - primary.top) / 4;
        second.rcWork = second.rcMonitor;
        screens.Left.rcMonitor = screens.Left.rcWork = primary;
        screens.Right = screens.Left;
        displays = {screens.Left, second};
    }
    //
    // With more than two, it is the main display and the one closest to it. One beside it comes before
    // one above or below.
    //
    const MONITORINFO *other = nullptr;
    LONG closest = LONG_MAX;
    for (const MONITORINFO &display : displays)
    {
        const RECT &r = display.rcMonitor;
        if (EqualRect(&r, &primary))
        {
            continue;
        }
        const LONG across = max(max(r.left - primary.right, primary.left - r.right), 0),
                   down = max(max(r.top - primary.bottom, primary.top - r.bottom), 0);
        const bool beside = r.left >= primary.right || r.right <= primary.left;
        const LONG distance = across + down + (beside ? 0 : LONG_MAX / 2);
        if (distance < closest)
        {
            closest = distance;
            other = &display;
        }
    }
    if (!other)
    {
        screens.Both = primary.right - primary.left > primary.bottom - primary.top;
        return screens;
    }
    const RECT &r = other->rcMonitor;
    (r.left < primary.left || (r.left == primary.left && r.top < primary.top) ? screens.Left
                                                                           : screens.Right) = *other;
    screens.Two = screens.Both = true;
    return screens;
}

std::vector<Page> g_pages;

bool g_desktop;

/*++

Routine Description:

    Andromeda has more views: for a single screen that is on, and for the display on the outside.
    These are the ones it uses while one thing has all of the display. The bar has the left screen, and
    the system tray the right one. A single display counts as both, so there it has the whole width.

--*/

void
ChoosePages()
{
    if (g_desktop)
    {
        g_pages = {
            {L"IncomingCall", CallingView::DesktopIncomingCall, BottomRight, 420, 460},
            {L"CallProgress", CallingView::DesktopCallProgress, Center, 420, 760, 0, 0, true},
            {L"MinimizedCallProgress", CallingView::DesktopMinimizedCallProgress, Top, 0, 96},
        };
        return;
    }
    g_pages = {
        {L"IncomingCall", CallingView::IncomingCallAnswerable, Columns, 0, 0, 4, 4, false, true},
        {L"IncomingCall", CallingView::VideoIncomingCallAnswerable, Columns, 0, 0, 0, 4, false, true},
        {L"CallProgress", CallingView::CallProgressFull, Columns, 0, 0, 5, 3, true, true},
        {L"MinimizedCallProgress", CallingView::MinimizedCallProgressExtension, Top, 0, 200},
    };
}

/*++

Routine Description:

    What the shell of the phone gives the coordinator: the views that may show, and the choice of the
    animations. The desktop views are allowed from the start, and have no animations.

--*/

void
AllowViews()
{
    if (g_desktop)
    {
        return;
    }
    //
    // The pages move over what is behind them, so the windows of this thread have no background.
    //
    if (const auto window = Window::Current())
    {
        if (const auto options = window.try_as<WindowPrivate>())
        {
            options->put_TransparentBackground(true);
        }
    }
    const int setViews = 28;
    auto views = single_threaded_vector<CallingView>();
    for (const Page &page : g_pages)
    {
        views.Append(page.View);
    }
    void *coordinator = get_abi(g_coordinator);
    const auto functions = *static_cast<void ***>(coordinator);
    check_hresult(reinterpret_cast<HRESULT(__stdcall *)(void *, void *)>(functions[setViews])(
        coordinator, get_abi(views)));

    //
    // In this build the coordinator ignores the choice of the animations, so it goes to the player of
    // the animations directly. All view models have the same one.
    //
    com_ptr<AnimationPlayer> player;
    const Object model = Get(g_coordinator, L"CallingShellCoordinator", L"CallProgressViewModel");
    const Object transitions = Get(model, L"CallProgressViewModel", L"VisibilityTransitioner");
    check_hresult(reinterpret_cast<::IUnknown *>(get_abi(transitions))
                      ->QueryInterface(__uuidof(AnimationPlayer), player.put_void()));
    static const auto transitioner = make_self<Transitioner>();
    check_hresult(player->SetTransitioner(transitioner.get()));
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnForeground, 0, 0,
                    WINEVENT_OUTOFCONTEXT);
}

void
Reserve(HWND window,
        const RECT *place)
{
    APPBARDATA bar = {sizeof(bar), window, WM_APPBAR, ABE_TOP};
    if (!place)
    {
        if (g_isBar)
        {
            SHAppBarMessage(ABM_REMOVE, &bar);
        }
        g_isBar = false;
        g_strip = {};
        return;
    }
    if (!g_reserve)
    {
        return;
    }
    if (!g_isBar)
    {
        g_isBar = SHAppBarMessage(ABM_NEW, &bar) != 0;
    }
    if (!g_isBar)
    {
        return;
    }
    bar.rc = *place;
    SHAppBarMessage(ABM_QUERYPOS, &bar);
    //
    // Setting it moves the other windows, and tells every bar to look again.
    //
    if (bar.rc.top != place->top || EqualRect(place, &g_strip))
    {
        return;
    }
    g_strip = bar.rc = *place;
    SHAppBarMessage(ABM_SETPOS, &bar);
}

LRESULT CALLBACK
WindowProcedure(HWND window,
                UINT message,
                WPARAM w,
                LPARAM l)
{
    Page *page = nullptr;
    for (Page &p : g_pages)
    {
        if (p.Window == window)
        {
            page = &p;
        }
    }
    switch (message)
    {
    case WM_SIZE:
        if (page && page->Island)
        {
            SetWindowPos(page->Island, nullptr, 0, 0, LOWORD(l), HIWORD(l),
                         SWP_NOZORDER | SWP_SHOWWINDOW);
        }
        return 0;
    case WM_SYSCOMMAND: // the small view takes the place of the button in the taskbar
        if (!page || !page->Main || ((w & 0xFFF0) != SC_MINIMIZE && (w & 0xFFF0) != SC_CLOSE))
        {
            break;
        }
        HideCallView();
        return 0;
    case WM_CLOSE: // nor does closing the window end the call
        if (page && page->Main)
        {
            HideCallView();
        }
        return 0;
    case WM_APP: // the content changed
        if (page && page->Visible)
        {
            Move(*page);
        }
        return 0;
    case WM_APP + 1:
        if (page && page->Visible)
        {
            LogTree(page->Source.Content(), 0);
        }
        return 0;
    case WM_APPBAR:
        if (!page || !page->Visible)
        {
            return 0;
        }
        if (w == ABN_POSCHANGED)
        {
            PostMessageW(window, WM_APP, 0, 0);
        }
        //
        // As the taskbar, it stays below a window that fills the display.
        //
        else if (w == ABN_FULLSCREENAPP)
        {
            SetWindowPos(window, l ? HWND_BOTTOM : HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if (page && page->Visible && (!page->Main || !g_desktop))
        {
            PostMessageW(window, WM_APP, 0, 0);
        }
        break;
    case WM_FOLLOW:
        if (page)
        {
            Follow(*page);
        }
        return 0;
    case WM_TIMER:
        if (page && w == TIMER_GONE)
        {
            KillTimer(window, w);
            Follow(*page, true);
            return 0;
        }
        break;
    case WM_GETMINMAXINFO:
        if (page && page->Main && g_desktop)
        {
            const UINT dpi = GetDpiForWindow(window);
            reinterpret_cast<MINMAXINFO *>(l)->ptMinTrackSize = {MulDiv(374, dpi, 96),
                                                                 MulDiv(560, dpi, 96)};
            return 0;
        }
        break;
    case WM_DPICHANGED:
    {
        if (page && (!page->Main || !g_desktop))
        {
            PostMessageW(window, WM_APP, 0, 0);
            return 0;
        }
        const RECT &r = *reinterpret_cast<const RECT *>(l);
        SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_MOUSEACTIVATE:
        if (page && !page->Main)
        {
            return MA_NOACTIVATE;
        }
        break;
    case WM_ENDSESSION:
        if (w)
        {
            PostQuitMessage(0);
        }
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

void
Open(Page &page)
{
    const bool main = page.Main, frame = main && g_desktop;
    DWORD extended = 0;
    if (!frame)
    {
        extended = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | (main ? 0 : WS_EX_NOACTIVATE);
    }
    if (!g_desktop)
    {
        extended |= WS_EX_NOREDIRECTIONBITMAP; // the pages slide in, over what is behind them
    }
    page.Window = CreateWindowExW(extended, L"InCallHost", L"", frame ? WS_OVERLAPPEDWINDOW : WS_POPUP,
                                  frame ? CW_USEDEFAULT : 0, 0, 100, 100, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    check_bool(page.Window != nullptr);
    //
    // For windows without a frame. Windows 10 does not know these.
    //
    const DWORD corners = !frame && page.Where != BottomRight ? 1 : 2,
                noBorder = 0xFFFFFFFE; // DWMWCP_DONOTROUND, DWMWCP_ROUND
    DwmSetWindowAttribute(page.Window, 33, &corners, sizeof(corners));
    if (corners == 1)
    {
        DwmSetWindowAttribute(page.Window, 34, &noBorder, sizeof(noBorder));
    }

    page.Source = Hosting::DesktopWindowXamlSource();
    auto native = page.Source.as<IDesktopWindowXamlSourceNative>();
    check_hresult(native->AttachToWindow(page.Window));
    check_hresult(native->get_WindowHandle(&page.Island));

    //
    // The view has to be known before there is a call: the page takes its layout from it when it
    // comes up.
    //
    const std::wstring model = std::wstring(page.Type) + L"ViewModel";
    page.Model = Get(g_coordinator, L"CallingShellCoordinator", model.c_str());
    auto content = Create(page.Type).as<UIElement>();
    if (page.Hides)
    {
        content.Visibility(Visibility::Collapsed);
    }
    Set(content, page.Type, L"ViewModel", page.Model);
    Set(content, page.Type, L"View", box_value(page.View));
    Controls::Grid grid;
    if (g_desktop)
    {
        grid = XamlReader::Load(
                   L"<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" "
                   L"Background=\"{ThemeResource ApplicationPageBackgroundThemeBrush}\"/>")
                   .as<Controls::Grid>();
    }
    grid.Children().Append(content);
    //
    // The pages for the desktop hide themselves for a video call, as the phone had others for that.
    // With those there are only these.
    //
    content.RegisterPropertyChangedCallback(
        UIElement::VisibilityProperty(),
        [&page](DependencyObject const &sender, DependencyProperty const &)
        {
            const auto element = sender.as<UIElement>();
            if (page.Hides)
            {
                PostMessageW(page.Window, WM_FOLLOW, 0, 0);
            }
            else if (page.Visible && element.Visibility() == Visibility::Collapsed)
            {
                element.Visibility(Visibility::Visible);
            }
        });
    content.RegisterPropertyChangedCallback(
        UIElement::OpacityProperty(),
        [&page](DependencyObject const &sender, DependencyProperty const &)
        {
            if (page.Where == Top && sender.as<UIElement>().Opacity() <= 0)
            {
                PostMessageW(page.Window, WM_FOLLOW, 0, 0);
            }
        });
    grid.Loaded([content](auto &&, auto &&) { WireInput(content, g_app->Types()); });
    if (g_looks.find(L"light") != g_looks.npos)
    {
        grid.RequestedTheme(ElementTheme::Light);
    }
    if (g_looks.find(L"dark") != g_looks.npos)
    {
        grid.RequestedTheme(ElementTheme::Dark);
    }
    if (g_looks.find(L"rtl") != g_looks.npos)
    {
        grid.FlowDirection(FlowDirection::RightToLeft);
    }
    if (main)
    {
        AddPrompt(content, page.Model, g_app->Types());
        WireHandle(content);
    }
    page.Source.Content(grid);
    const HWND window = page.Window;
    SetFrameColor(window, grid.ActualTheme());
    grid.ActualThemeChanged([window](FrameworkElement const &sender, Object const &)
                            { SetFrameColor(window, sender.ActualTheme()); });
    const WTA_OPTIONS noIcon = {WTNCA_NODRAWICON | WTNCA_NOSYSMENU,
                                WTNCA_NODRAWICON | WTNCA_NOSYSMENU};
    if (frame)
    {
        SetWindowThemeAttribute(page.Window, WTA_NONCLIENT, const_cast<WTA_OPTIONS *>(&noIcon),
                                sizeof(noIcon));
    }
    Move(page);
    page.Model.as<Data::INotifyPropertyChanged>().PropertyChanged(
        [&page, window](Object const &, Data::PropertyChangedEventArgs const &change)
        {
            const hstring name = change.PropertyName();
            if (name == L"IsViewVisible" || name.empty())
            {
                Follow(page);
            }
            else if (!page.Main && page.Visible)
            {
                PostMessageW(window, WM_APP, 0, 0);
            }
            if (page.Main && (name == L"CallIdentifier" || name.empty()))
            {
                SetWindowTextW(
                    window, unbox_value_or<hstring>(
                                Get(page.Model, L"CallProgressViewModel", L"CallIdentifier"), L"")
                                .c_str());
            }
        });
    Follow(page);
}

void __stdcall
OnDisplay(boolean on)
{
    WatchProximity(on != 0);
}
