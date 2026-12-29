/*++

Module Name:

    Input.cpp

Abstract:

    Forward keyboard and accessibility activation to the original 19041
    keypad command. The page handles touch, hold and flyout selection.

--*/

#include "Page.h"
#include "KeyActivation.h"

#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>

namespace CallWindow
{
using namespace winrt;
using namespace Xaml::Controls;

namespace
{
//
// KeypadButton calls this command with the original PrimaryContent.
//
struct __declspec(uuid("d4864757-61b6-34e0-9f57-14e9eb1af5bb")) Tap : ::IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Execute(HSTRING key) = 0;
};

Object Read(Xaml::Markup::IXamlMetadataProvider const& types, Object const& object,
            const wchar_t *type, const wchar_t *name)
{
    auto info = types.GetXamlType(hstring(CALLING) + type);
    if (info)
    {
        if (auto member = info.GetMember(name))
        {
            return member.GetValue(object);
        }
    }

    return nullptr;
}

void WireKey(Primitives::ButtonBase const& key, std::weak_ptr<PageInput> const& owner);
}

class PageInput : public std::enable_shared_from_this<PageInput>
{
public:
    explicit PageInput(Xaml::Markup::IXamlMetadataProvider const& types) :
        m_types(types)
    {
    }

    void Visit(Xaml::DependencyObject const& node)
    {
        if (get_class_name(node) == CALLING L"KeypadButton")
        {
            auto key = node.as<Primitives::ButtonBase>();

            //
            // A press-mode Click can precede the routed PointerPressed handler.
            //
            if (key.ClickMode() == ClickMode::Release)
            {
                WireKey(key, weak_from_this());
            }
        }

        int count = Xaml::Media::VisualTreeHelper::GetChildrenCount(node);
        for (int i = 0; i < count; ++i)
        {
            Visit(Xaml::Media::VisualTreeHelper::GetChild(node, i));
        }
    }

    void ActivateKey(Primitives::ButtonBase const& key, KeyActivation const& gate)
    {
        if (!key.IsEnabled() || key.Command() || m_invoking)
        {
            return;
        }

        Invocation busy(m_invoking);
        auto label = unbox_value_or<hstring>(Read(m_types, key, L"KeypadButton", L"PrimaryContent"), L"");
        if (gate.Accept({label.c_str(), label.size()}))
        {
            auto tap = Read(m_types, key, L"KeypadButton", L"TappedCommand").try_as<Tap>();
            if (tap)
            {
                //
                // Send a single tap. Holding already drives continuous tones.
                //
                tap->Execute(static_cast<HSTRING>(get_abi(label)));
            }
        }
    }

private:
    struct Invocation
    {
        bool& active;

        explicit Invocation(bool& state) :
            active(state)
        {
            active = true;
        }

        ~Invocation()
        {
            active = false;
        }
    };

    Xaml::Markup::IXamlMetadataProvider m_types;
    bool m_invoking = false;
};

namespace
{
//
// Track pointer activation until the dispatcher has delivered its Click.
// The native keypad handles that tap, leaving keyboard and accessibility
// activation to the Click handler below.
//
void WireKey(Primitives::ButtonBase const& key, std::weak_ptr<PageInput> const& owner)
{
    auto gate = std::make_shared<KeyActivation>();
    using Xaml::Input::PointerEventHandler;
    using Xaml::Input::PointerRoutedEventArgs;

    key.AddHandler(Xaml::UIElement::PointerPressedEvent(),
        box_value(PointerEventHandler([gate](Object const&, PointerRoutedEventArgs const& event)
        {
            gate->Press(event.Pointer().PointerId());
        })), true);

    auto retire = box_value(PointerEventHandler([gate](Object const& sender, PointerRoutedEventArgs const& event)
    {
        auto id = gate->Find(event.Pointer().PointerId());
        if (id)
        {
            sender.as<Xaml::UIElement>().Dispatcher().RunAsync(
                Windows::UI::Core::CoreDispatcherPriority::Low,
                [gate, id]
                {
                    gate->Retire(id);
                });
        }
    }));

    key.AddHandler(Xaml::UIElement::PointerReleasedEvent(), retire, true);
    key.AddHandler(Xaml::UIElement::PointerCanceledEvent(), retire, true);
    key.AddHandler(Xaml::UIElement::PointerCaptureLostEvent(), retire, true);

    key.Click([owner, gate](Object const& sender, Xaml::RoutedEventArgs const&) noexcept
    {
        if (auto self = owner.lock())
        {
            try
            {
                self->ActivateKey(sender.as<Primitives::ButtonBase>(), *gate);
            }
            catch (...)
            {
                //
                // A failed command may already have sent the tone.
                //
            }
        }
    });
}
}

std::shared_ptr<PageInput> BindInput(Xaml::FrameworkElement const& root, App& app)
{
    auto result = std::make_shared<PageInput>(app.Types());

    root.Loaded([owner = std::weak_ptr<PageInput>(result)]
        (Object const& sender, Xaml::RoutedEventArgs const&) mutable
    {
        if (auto input = owner.lock())
        {
            owner.reset();

            try
            {
                input->Visit(sender.as<Xaml::FrameworkElement>());
            }
            catch (winrt::hresult_error const&)
            {
                //
                // The page can load without the optional input metadata.
                //
            }
        }
    });

    return result;
}
}
