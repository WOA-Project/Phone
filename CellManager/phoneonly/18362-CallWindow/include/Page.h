/*++

Module Name:

    Page.h

Abstract:

    Application, window and input support for the four views in the
    original Phone calling component.

--*/

#pragma once

#include <windows.h>
#include <inspectable.h>
#include <activation.h>

#undef GetCurrentTime

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <memory>
#include <string>

#include "Visibility.h"
#include "../../CallingShellPresenters/include/Controller.h"

#define CALLING L"WindowsInternal.ComposableShell.Experiences.Calling."

namespace CallWindow
{
//
// Values passed to the coordinator and to each page's View property.
//
enum class CallingView : int32_t
{
    IncomingCallAnswerable = 1,
    MinimizedCallProgressExtension = 4,
    CallProgressFull = 7,
    VideoIncomingCallAnswerable = 9
};

namespace Xaml = winrt::Windows::UI::Xaml;
using Object = winrt::Windows::Foundation::IInspectable;

winrt::com_ptr<::IActivationFactory> Factory(std::wstring const& name);
Object Create(std::wstring const& type);

struct App : Xaml::ApplicationT<App, Xaml::Markup::IXamlMetadataProvider>
{
    Xaml::Markup::IXamlMetadataProvider Types();
    Xaml::Markup::IXamlType GetXamlType(Xaml::Interop::TypeName const& type);
    Xaml::Markup::IXamlType GetXamlType(winrt::hstring const& name);

    winrt::com_array<Xaml::Markup::XmlnsDefinition> GetXmlnsDefinitions()
    {
        return {};
    }

    Xaml::Markup::IXamlMember Member(std::wstring const& type, const wchar_t *property);
    Object Get(Object const& value, std::wstring const& type, const wchar_t *property);

private:
    Xaml::Markup::IXamlMetadataProvider m_types{nullptr};
};

void ConfigureViews(App& app, Object const& coordinator);

class PageInput;

std::shared_ptr<PageInput> BindInput(Xaml::FrameworkElement const& root, App& app);

//
// Each calling view has its own top-level window and XAML island.
//
class Page final
{
public:
    explicit Page(CallingView view) :
        m_view(view)
    {
    }

    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;
    ~Page();

    void Open(App& app, Object const& coordinator, IController *controller);
    bool Translate(MSG& message);

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);

    static constexpr wchar_t ClassName[] = L"CellManager.CallWindow";

private:
    void Follow();
    void Layout();

    const CallingView m_view;
    HWND m_window = nullptr;
    HWND m_island = nullptr;
    Xaml::Hosting::DesktopWindowXamlSource m_source{nullptr};
    winrt::com_ptr<IDesktopWindowXamlSourceNative2> m_native;

    Xaml::UIElement m_element{nullptr};
    Xaml::Data::INotifyPropertyChanged m_model{nullptr};
    Xaml::Markup::IXamlMember m_visible{nullptr};

    winrt::event_token m_changed{};
    int64_t m_visibility = 0;
    int64_t m_opacity = 0;
    bool m_bound = false;

    ViewState m_state;
    std::shared_ptr<PageInput> m_input;
    winrt::com_ptr<IController> m_controller;
    bool m_closing = false;
};
}

namespace winrt::impl
{
template<>
struct category<CallWindow::CallingView>
{
    using type = enum_category;
};

template<>
inline constexpr auto& name_v<CallWindow::CallingView> = CALLING L"CallingView";
}
