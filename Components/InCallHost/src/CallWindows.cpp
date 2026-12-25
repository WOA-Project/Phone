/*++

Module Name:

    CallWindows.cpp

Abstract:

    The three windows of a call: the incoming call, the call itself, and the small one at the
    top of the display.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "Host.h"
#include "Input.h"
#include "Prompt.h"

namespace
{
Page &g_progress = g_pages[1];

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
const UINT WM_APPBAR = WM_APP + 2;

bool g_isBar;

RECT g_strip; // empty: none

void
MoveBar(Page &page)
{
    const UINT dpi = GetDpiForWindow(page.Window);
    MONITORINFO monitor = {sizeof(monitor)};
    GetMonitorInfoW(MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), &monitor);
    RECT place = monitor.rcMonitor;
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

void
Follow(Page &page)
{
    const bool visible = unbox_value_or<bool>(
        Get(page.Model, (std::wstring(page.Type) + L"ViewModel").c_str(), L"IsViewVisible"), false);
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
    //
    // The small page leaves it to the animations of the original shell to make it visible.
    //
    page.Source.Content().as<Controls::Grid>().Children().GetAt(0).Visibility(Visibility::Visible);
    Move(page);
    //
    // An incoming call must not take the keyboard from what the user is doing.
    //
    ShowWindow(page.Window, page.Where == Center && !g_test ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
    if (page.Where == Center && !g_test)
    {
        SetForegroundWindow(page.Window);
    }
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

Page g_pages[3] = {
    {L"IncomingCall", CallingView::DesktopIncomingCall, BottomRight, 420, 460},
    {L"CallProgress", CallingView::DesktopCallProgress, Center, 420, 760},
    {L"MinimizedCallProgress", CallingView::DesktopMinimizedCallProgress, Top, 0, 96},
};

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
        if (page != &g_progress || ((w & 0xFFF0) != SC_MINIMIZE && (w & 0xFFF0) != SC_CLOSE))
        {
            break;
        }
        HideCallView();
        return 0;
    case WM_CLOSE: // nor does closing the window end the call
        if (page == &g_progress)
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
        if (page && page->Visible && page->Where != Center)
        {
            PostMessageW(window, WM_APP, 0, 0);
        }
        break;
    case WM_GETMINMAXINFO:
        if (page == &g_progress)
        {
            const UINT dpi = GetDpiForWindow(window);
            reinterpret_cast<MINMAXINFO *>(l)->ptMinTrackSize = {MulDiv(434, dpi, 96),
                                                                 MulDiv(560, dpi, 96)};
            return 0;
        }
        break;
    case WM_DPICHANGED:
    {
        if (page && page->Where != Center)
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
        if (page && page->Where != Center)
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
    const bool main = page.Where == Center;
    page.Window =
        CreateWindowExW(main ? 0 : WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                        L"InCallHost", L"", main ? WS_OVERLAPPEDWINDOW : WS_POPUP, CW_USEDEFAULT, 0,
                        100, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    check_bool(page.Window != nullptr);
    //
    // For windows without a frame. Windows 10 does not know these.
    //
    const DWORD corners = page.Where == Top ? 1 : 2,
                noBorder = 0xFFFFFFFE; // DWMWCP_DONOTROUND, DWMWCP_ROUND
    DwmSetWindowAttribute(page.Window, 33, &corners, sizeof(corners));
    if (page.Where == Top)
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
    Set(content, page.Type, L"ViewModel", page.Model);
    Set(content, page.Type, L"View", box_value(page.View));
    const std::wstring background =
        L"<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" Background=\"{ThemeResource ApplicationPageBackgroundThemeBrush}\"/>";
    auto grid = XamlReader::Load(background).as<Controls::Grid>();
    grid.Children().Append(content);
    //
    // The pages for the desktop hide themselves for a video call, as the phone had others for that.
    // Here there are only these.
    //
    content.RegisterPropertyChangedCallback(
        UIElement::VisibilityProperty(),
        [&page](DependencyObject const &sender, DependencyProperty const &)
        {
            const auto element = sender.as<UIElement>();
            if (page.Visible && element.Visibility() == Visibility::Collapsed)
            {
                element.Visibility(Visibility::Visible);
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
    if (page.Where == Center)
    {
        AddPrompt(grid, page.Model, g_app->Types());
    }
    page.Source.Content(grid);
    const HWND window = page.Window;
    SetFrameColor(window, grid.ActualTheme());
    grid.ActualThemeChanged([window](FrameworkElement const &sender, Object const &)
                            { SetFrameColor(window, sender.ActualTheme()); });
    const WTA_OPTIONS noIcon = {WTNCA_NODRAWICON | WTNCA_NOSYSMENU,
                                WTNCA_NODRAWICON | WTNCA_NOSYSMENU};
    if (main)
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
            else if (page.Where != Center && page.Visible)
            {
                PostMessageW(window, WM_APP, 0, 0);
            }
            if (page.Where == Center && (name == L"CallIdentifier" || name.empty()))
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
