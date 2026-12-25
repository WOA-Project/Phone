/*++

Module Name:

    Host.h

Abstract:

    What the sources of the call windows share.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#pragma once

#include <windows.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <unknwn.h>
#include <inspectable.h>
#include <cmath>
#include <limits>
#include <string>
#include <vector>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.Resources.Core.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Sensors.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include "ActionDialogs.h"
#include "Compat.h"

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Markup;
using Object = Windows::Foundation::IInspectable;

#define CALLING L"WindowsInternal.ComposableShell.Experiences.Calling."

//
// Of the original. A page picks its layout by it.
//
enum class CallingView : int32_t
{
    IncomingCallAnswerable = 1,
    MinimizedCallProgressExtension = 4,
    CallProgressFull = 7,
    VideoIncomingCallAnswerable = 9,
    DesktopIncomingCall = 14,
    DesktopMinimizedCallProgress = 15,
    DesktopCallProgress = 16
};

namespace winrt::impl
{
template <> struct category<CallingView>
{
    using type = enum_category;
};

template <> inline constexpr auto &name_v<CallingView> = CALLING L"CallingView";

} // namespace winrt::impl

typedef HRESULT(WINAPI *GetFactoryFunction)(HSTRING,
                                            void **);

//
// The owner of all view models. Which one it is depends on the shell that hosts it; this one brings
// its own presenters.
//
//
// The number of the desktop shell. It also makes the presenters, which Andromeda (0) expects from its
// shell. Apart from that the number only decides which view is allowed first, see AllowViews.
//
const int composer = 2;

struct CoordinatorStatics : ::IInspectable
{
    virtual HRESULT __stdcall
    GetForComposer(int composer,
                   void **coordinator) = 0;
    virtual HRESULT __stdcall
    ReleaseForComposer(int composer) = 0;
};

const GUID IID_CoordinatorStatics = {
    0xE71DAB86, 0x3DA8, 0x3728, {0xB9, 0x9C, 0x47, 0x88, 0x95, 0x2F, 0x96, 0xED}};

//
// Andromeda divides its two screens into eight columns, and gives a page some of them at full height.
// The desktop places were for the desktop views.
//
enum Place
{
    Columns,
    BottomRight,
    Center,
    Top
};

struct Page
{
    const wchar_t *Type; // of the page; its view model is called the same
    CallingView View;
    Place Where;
    int Width, Height; // at 96 dpi. The one at the top is as wide as the display.
    int Column, ColumnSpan;
    bool Main;  // the call itself. For the desktop view it has a frame.
    bool Hides; // the page knows itself when it is not the one to show
    HWND Window, Island;
    Hosting::DesktopWindowXamlSource Source{nullptr};
    Object Model{nullptr};
    bool Visible;
};

struct App;

extern GetFactoryFunction g_getFactory;

extern bool g_test, g_reserve;

extern std::wstring g_folder, g_looks;

void
Log(const std::wstring &text);

void
Report(const WCHAR *text);

LONG CALLBACK
LogCrash(EXCEPTION_POINTERS *exception);

com_ptr<::IUnknown>
Factory(const std::wstring &name);

Object
Create(const std::wstring &name);

extern com_ptr<App> g_app;

Object
Get(Object const &object,
    const wchar_t *type,
    const wchar_t *member);

void
Set(Object const &object,
    const wchar_t *type,
    const wchar_t *member,
    Object const &value);

extern Object g_coordinator;

//
// The views and places are those of the phone, unless the setting asks for those of the desktop.
//
extern bool g_desktop;

extern std::vector<Page> g_pages;

//
// The left and the right screen of the phone. With two displays these are the screens, whatever
// their size and arrangement. A single one that is wider than high counts as both of them, and a
// single high one is the right screen, as on the folded phone.
//
struct Screens
{
    MONITORINFO Left, Right; // the same if there is one display
    bool Two;                // displays
    bool Both;               // screens
};

Screens
FindScreens();

void
ChoosePages();

void
AllowViews();

void
Reserve(HWND window,
        const RECT *place);

LRESULT CALLBACK
WindowProcedure(HWND window,
                UINT message,
                WPARAM w,
                LPARAM l);

void
Open(Page &page);

void __stdcall
OnDisplay(boolean on);

struct App : ApplicationT<App, IXamlMetadataProvider>
{
    IXamlMetadataProvider
    Types()
    {
        if (!m_types)
        {
            m_types = Create(L"CallingControls_XamlTypeInfo.XamlMetaDataProvider")
                          .as<IXamlMetadataProvider>();
        }
        return m_types;
    }

    IXamlType
    GetXamlType(Interop::TypeName const &type)
    {
        const IXamlType found = Types().GetXamlType(type);
        return found || !ActionDialogTypes() ? found : ActionDialogTypes().GetXamlType(type);
    }

    IXamlType
    GetXamlType(hstring const &name)
    {
        const IXamlType found = Types().GetXamlType(name);
        return found || !ActionDialogTypes() ? found : ActionDialogTypes().GetXamlType(name);
    }

    com_array<XmlnsDefinition>
    GetXmlnsDefinitions()
    {
        return {};
    }

  private:
    IXamlMetadataProvider m_types{nullptr};
};
