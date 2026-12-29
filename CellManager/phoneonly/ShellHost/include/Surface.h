/*++

Module Name:

    Surface.h

Abstract:

    The application supplies the original shell component's XAML metadata
    to the desktop island. The component owns the controls and their model.

--*/

#pragma once

#include <windows.h>
#include <inspectable.h>
#include <activation.h>
#include <roapi.h>

#undef GetCurrentTime

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>

namespace ShellHost
{
namespace Xaml = winrt::Windows::UI::Xaml;
using Object = winrt::Windows::Foundation::IInspectable;

class VolumeSurface final
{
public:
    //
    // Resolve the original app-local component and resources before XAML
    // starts. No registration or system-wide loader changes are needed.
    //
    VolumeSurface();

    Xaml::Markup::IXamlMetadataProvider Metadata();
    Xaml::UIElement CreateContent();

private:
    using GetFactory = HRESULT (WINAPI *)(HSTRING, ::IActivationFactory **);

    Object Activate(PCWSTR name) const;

    GetFactory m_getFactory = nullptr;
    Xaml::Markup::IXamlMetadataProvider m_provider{nullptr};
    Object m_audio{nullptr};
    Object m_model{nullptr};
};

struct Application : Xaml::ApplicationT<Application, Xaml::Markup::IXamlMetadataProvider>
{
    explicit Application(VolumeSurface& surface) :
        m_surface(surface)
    {
    }

    Xaml::Markup::IXamlType GetXamlType(Xaml::Interop::TypeName const& type)
    {
        return m_surface.Metadata().GetXamlType(type);
    }

    Xaml::Markup::IXamlType GetXamlType(winrt::hstring const& name)
    {
        return m_surface.Metadata().GetXamlType(name);
    }

    winrt::com_array<Xaml::Markup::XmlnsDefinition> GetXmlnsDefinitions()
    {
        return m_surface.Metadata().GetXmlnsDefinitions();
    }

private:
    VolumeSurface& m_surface;
};
}
