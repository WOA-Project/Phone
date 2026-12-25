/*++

Module Name:

    Input.cpp

Abstract:

    The lists of the pages (reply by text, remind me, roster, private) run their command on
    Tapped, and the keys of the dial pad on touch and mouse alone. A menu closes with the click
    that comes before Tapped, though, and then XAML raises no Tapped any more: choosing
    something did nothing. The keyboard and screen readers never raise it. So both get a Click
    here.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <unknwn.h>
#include <inspectable.h>
#include <memory>
#include <string>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include "Input.h"

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using Object = Windows::Foundation::IInspectable;

#define CALLING L"WindowsInternal.ComposableShell.Experiences.Calling."

namespace
{
Markup::IXamlMetadataProvider g_types{nullptr};

Object
Get(Object const &object,
    const wchar_t *type,
    const wchar_t *member)
{
    return g_types.GetXamlType(hstring(CALLING) + type).GetMember(member).GetValue(object);
}

//
// What the list shows, as the original asks for it: a vector of its own item class.
//
struct __declspec(uuid("b32bdca4-5e52-5b27-bc5d-d66a1a268c2a")) Items : ::IInspectable
{
    virtual HRESULT __stdcall
    GetAt(UINT index,
          void **item) = 0;
    virtual HRESULT __stdcall
    get_Size(UINT *size) = 0;
};

//
// The command of a key of the dial pad. It takes what is written on the key.
//
struct __declspec(uuid("d4864757-61b6-34e0-9f57-14e9eb1af5bb")) KeyCommand : ::IInspectable
{
    virtual HRESULT __stdcall
    Execute(HSTRING key) = 0;
};

void
Choose(MenuFlyout const &menu,
       Object const &chosen)
{
    uint32_t index = 0;
    UINT count;
    com_ptr<Items> items;
    const auto source = Get(menu, L"BindableFlyout", L"ItemsSource");
    const auto command = Get(menu, L"BindableFlyout", L"ItemTapped").try_as<Input::ICommand>();
    if (!source || !command || !menu.Items().IndexOf(chosen.as<MenuFlyoutItemBase>(), index))
    {
        return;
    }
    check_hresult(reinterpret_cast<::IUnknown *>(get_abi(source))
                      ->QueryInterface(__uuidof(Items), items.put_void()));
    check_hresult(items->get_Size(&count));
    index -= menu.Items().Size() - count; // the roster has a heading above
    Object item{nullptr};
    if (index < count && SUCCEEDED(items->GetAt(index, put_abi(item))) && command.CanExecute(item))
    {
        command.Execute(item);
    }
}

void
WireMenu(MenuFlyout const &menu)
{
    for (auto const &entry : menu.Items())
    {
        const auto item = entry.try_as<MenuFlyoutItem>();
        if (!item || !item.IsTapEnabled())
        {
            continue; // has it already
        }
        item.IsTapEnabled(false); // else the command could run twice
        item.Click(
            [menu = make_weak(menu)](Object const &sender, RoutedEventArgs const &)
            {
                if (auto list = menu.get())
                {
                    Choose(list, sender);
                }
            });
    }
}

void
WireKey(Primitives::ButtonBase const &key)
{
    const auto touched = std::make_shared<bool>(false);
    key.AddHandler(
        UIElement::PointerPressedEvent(),
        box_value(Input::PointerEventHandler([touched](auto &&, auto &&) { *touched = true; })),
        true);
    key.AddHandler(
        UIElement::PointerCaptureLostEvent(),
        box_value(Input::PointerEventHandler([touched](auto &&, auto &&) { *touched = false; })),
        true);
    key.Click(
        [touched](Object const &sender, RoutedEventArgs const &)
        {
            if (*touched)
            {
                return; // Tapped follows
            }
            const auto object = Get(sender, L"KeypadButton", L"TappedCommand");
            const auto text =
                unbox_value_or<hstring>(Get(sender, L"KeypadButton", L"PrimaryContent"), L"");
            com_ptr<KeyCommand> command;
            if (object && SUCCEEDED(reinterpret_cast<::IUnknown *>(get_abi(object))
                                        ->QueryInterface(__uuidof(KeyCommand), command.put_void())))
            {
                command->Execute(static_cast<HSTRING>(get_abi(text)));
            }
        });
}
} // namespace

void
WireInput(DependencyObject const &page,
          Markup::IXamlMetadataProvider const &types)
{
    g_types = types;
    if (auto button = page.try_as<Button>())
    {
        //
        // All menus of the pages are the original's BindableFlyout, though they call themselves
        // MenuFlyout.
        //
        if (const auto menu = button.Flyout().try_as<MenuFlyout>())
        {
            //
            // The entries are made anew when the list changes, before or after it opens.
            //
            menu.Opening([](Object const &sender, Object const &)
                         { WireMenu(sender.as<MenuFlyout>()); });
            menu.Opened([](Object const &sender, Object const &)
                        { WireMenu(sender.as<MenuFlyout>()); });
        }
    }
    if (get_class_name(page) == CALLING L"KeypadButton")
    {
        WireKey(page.as<Primitives::ButtonBase>());
    }
    for (int i = 0; i < Media::VisualTreeHelper::GetChildrenCount(page); i++)
    {
        WireInput(Media::VisualTreeHelper::GetChild(page, i), types);
    }
}
