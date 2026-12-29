/*++

Module Name:

    Page.cpp

Abstract:

    Desktop XAML islands for the calling pages. Each view and its model
    determine when to show its window. Closing a window leaves the call
    state unchanged.

--*/

#include "Page.h"
#include "Placement.h"

#include <limits>

namespace CallWindow
{
using namespace winrt;

namespace
{
constexpr UINT Refresh = WM_APP + 31;
constexpr UINT Reposition = WM_APP + 32;

constexpr CallingView Bar = CallingView::MinimizedCallProgressExtension;
constexpr CallingView Progress = CallingView::CallProgressFull;
}

void Page::Open(App& app, Object const& coordinator, IController *controller)
{
    m_controller.copy_from(controller);

    //
    // Only the full call progress window may take keyboard focus.
    //
    const DWORD flags = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP |
                        (m_view == Progress ? 0 : WS_EX_NOACTIVATE);
    m_window = CreateWindowExW(flags, ClassName, L"", WS_POPUP, 0, 0, 1, 1,
                               nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_window)
    {
        throw_last_error();
    }

    m_source = Xaml::Hosting::DesktopWindowXamlSource();
    m_native = m_source.as<IDesktopWindowXamlSourceNative2>();
    check_hresult(m_native->AttachToWindow(m_window));
    check_hresult(m_native->get_WindowHandle(&m_island));

    //
    // Both incoming views share the same control and view model.
    //
    const std::wstring type = m_view == Progress ? L"CallProgress" :
                              m_view == Bar      ? L"MinimizedCallProgress" :
                                                   L"IncomingCall";
    const auto modelName = type + L"ViewModel";
    auto model = app.Get(coordinator, L"CallingShellCoordinator", modelName.c_str());
    m_model = model.as<Xaml::Data::INotifyPropertyChanged>();
    m_element = Create(type).as<Xaml::UIElement>();

    if (m_view == Bar)
    {
        m_visible = app.Member(modelName, L"IsViewVisible");
    }
    else
    {
        m_element.Visibility(Xaml::Visibility::Collapsed);
    }

    app.Member(type, L"ViewModel").SetValue(m_element, model);
    app.Member(type, L"View").SetValue(m_element, box_value(m_view));

    //
    // Defer layout until the property change notification has returned.
    //
    auto refresh = [window = m_window](auto const&, auto const&) noexcept
    {
        PostMessageW(window, Refresh, 0, 0);
    };

    m_visibility = m_element.RegisterPropertyChangedCallback(Xaml::UIElement::VisibilityProperty(), refresh);
    if (m_view == Bar)
    {
        m_opacity = m_element.RegisterPropertyChangedCallback(Xaml::UIElement::OpacityProperty(), refresh);
    }

    m_changed = m_model.PropertyChanged(refresh);
    m_bound = true;

    //
    // The original control is the island root. Its visual tree, pointer
    // handling and gripper belong to CallingControls.
    //
    if (m_view == Progress)
    {
        m_input = BindInput(m_element.as<Xaml::FrameworkElement>(), app);
    }

    m_source.Content(m_element);

    Layout();
    Follow();
}

void Page::Layout()
{
    const int view = static_cast<int>(m_view);
    UINT dpi = 0;
    auto bounds = Place(m_window, view, &dpi);
    if (IsRectEmpty(&bounds))
    {
        throw_hresult(HRESULT_FROM_WIN32(ERROR_INVALID_MONITOR_HANDLE));
    }

    //
    // Use the display's scale for both measurement and placement. Round
    // once, after converting the original control's desired height to pixels.
    //
    if (m_state.Shown() && m_view != Progress)
    {
        const auto width = static_cast<float>(bounds.right - bounds.left) * 96.0f / static_cast<float>(dpi);
        m_element.Measure({width, std::numeric_limits<float>::infinity()});

        bounds = Screens::FitHeight(bounds, dpi, m_element.DesiredSize().Height);
        m_element.InvalidateMeasure();
    }

    check_bool(SetWindowPos(m_window, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                            bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE));
}

//
// Read the current properties after XAML has dispatched the change.
// The strip fades in place. The other views collapse themselves.
//
void Page::Follow()
{
    const bool shown = m_element.Visibility() == Xaml::Visibility::Visible;
    const bool visible = m_view == Bar
        ? unbox_value_or<bool>(m_visible.GetValue(m_model), false)
        : shown;

    const bool fading = m_view == Bar && shown && m_element.Opacity() > 0;
    const auto action = m_state.Update(visible, fading);

    if (visible && m_state.Shown())
    {
        if (m_view == Bar && m_element.Visibility() != Xaml::Visibility::Visible)
        {
            m_element.Visibility(Xaml::Visibility::Visible);
        }

        Layout();
        if (action == ViewAction::Show)
        {
            ShowWindow(m_window, m_view == Progress ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
        }
    }
    else if (action == ViewAction::Hide)
    {
        ShowWindow(m_window, SW_HIDE);
    }
}

bool Page::Translate(MSG& message)
{
    //
    // The top-level window can have focus before the island does. Move
    // focus into the island only when the user presses Tab or Shift+Tab.
    //
    if (message.hwnd == m_window && message.message == WM_KEYDOWN && message.wParam == VK_TAB &&
        m_view == Progress && m_state.Shown() && !m_state.Waiting() && !m_source.HasFocus() &&
        !(GetKeyState(VK_CONTROL) & 0x8000))
    {
        using namespace Xaml::Hosting;
        using Reason = XamlSourceFocusNavigationReason;

        const auto reason = (GetKeyState(VK_SHIFT) & 0x8000) ? Reason::Last : Reason::First;
        if (m_source.NavigateFocus(XamlSourceFocusNavigationRequest(reason)).WasFocusMoved())
        {
            return true;
        }
    }

    BOOL handled = FALSE;
    check_hresult(m_native->PreTranslateMessage(&message, &handled));
    if (!handled && message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE &&
        m_state.Shown() && !m_state.Waiting() && m_view == Progress &&
        (message.hwnd == m_window || IsChild(m_window, message.hwnd)))
    {
        //
        // Ignore repeats so Escape leaves the view behind the picker open.
        //
        return (message.lParam & (1L << 30)) ||
               (m_controller->IsInitialized() && m_controller->OnBackKey());
    }

    return handled != FALSE;
}

LRESULT CALLBACK Page::Procedure(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_NCCREATE)
    {
        auto creation = reinterpret_cast<CREATESTRUCTW *>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }

    auto page = reinterpret_cast<Page *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (page && !page->m_closing)
    {
        try
        {
            switch (message)
            {
            case WM_SIZE:
                if (page->m_island)
                {
                    SetWindowPos(page->m_island, nullptr, 0, 0, LOWORD(l), HIWORD(l),
                                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                }
                return 0;

            case WM_MOUSEACTIVATE:
                if (page->m_view != Progress)
                {
                    return MA_NOACTIVATE;
                }
                break;

            case WM_DPICHANGED:
            case WM_DISPLAYCHANGE:
                PostMessageW(window, Reposition, 0, 0);
                return 0;

            case Reposition:
                if (page->m_bound)
                {
                    page->Layout();
                }
                return 0;

            case Refresh:
                if (page->m_bound)
                {
                    page->Follow();
                }
                return 0;

            case WM_SYSCOMMAND:
                if (!UseStrip(page->m_view == Progress, w))
                {
                    break;
                }
                [[fallthrough]];

            case WM_CLOSE:
                if (page->m_view == Progress && page->m_state.CanMinimize() &&
                    page->m_controller->IsInitialized())
                {
                    //
                    // The 19041 coordinator makes the same request on occlusion.
                    //
                    page->m_controller->HideWindows();
                }
                return 0;

            case WM_ENDSESSION:
                if (w)
                {
                    PostQuitMessage(0);
                }
                return 0;
            }
        }
        catch (...)
        {
            PostQuitMessage(to_hresult());
            return 0;
        }
    }

    return DefWindowProcW(window, message, w, l);
}

Page::~Page()
{
    m_closing = true;
    m_input.reset();

    if (m_bound)
    {
        m_model.PropertyChanged(m_changed);
    }

    if (m_element)
    {
        try
        {
            if (m_visibility)
            {
                m_element.UnregisterPropertyChangedCallback(
                    Xaml::UIElement::VisibilityProperty(), m_visibility);
            }

            if (m_opacity)
            {
                m_element.UnregisterPropertyChangedCallback(
                    Xaml::UIElement::OpacityProperty(), m_opacity);
            }
        }
        catch (...)
        {
            //
            // Continue closing the island if XAML has already torn down the page.
            //
        }
    }

    if (m_source)
    {
        try
        {
            m_source.Content(nullptr);
        }
        catch (...)
        {
            //
            // The source still needs to be closed if detaching the page fails.
            //
        }

        try
        {
            m_source.Close();
        }
        catch (...)
        {
            //
            // The host window belongs to this page even if Close fails.
            //
        }
    }

    if (m_window)
    {
        SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
        DestroyWindow(m_window);
    }
}
}
