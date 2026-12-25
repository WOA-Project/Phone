/*++

Module Name:

    ViewHelpers.h

Abstract:

    What the pages share.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include "Views.h"
#include "Texts.h"
#include "TypeInfo.h"

using WUX::RoutedEventHandler;
using WUXC::TextBlock;

namespace CallsApp
{
#define LOAD(Page)                                                                                 \
    WUX::Application::LoadComponent(this, ref new WF::Uri(L"ms-appx:///" Page L".xaml"),           \
                                    WUXC::Primitives::ComponentResourceLocation::Application)

namespace Views
{
using DataContextHandler =
    WF::TypedEventHandler<WUX::FrameworkElement ^, WUX::DataContextChangedEventArgs ^>;

} // namespace Views

Object ^
Resource(wchar_t const *name);

void FollowMenuKey(WUXC::ItemsControl ^list);

ItemView ^
FooterView(Object ^target);

void
ShowVoicemailCount(Parts &parts,
                   int button,
                   int text,
                   int smallIcon,
                   int icon);

bool
HasTwoSims();

namespace Views
{
ItemView ^
WithMenu(ItemView ^view,
         std::function<bool(ItemView ^)> before);

} // namespace Views

template <typename T>
    static T ^Convert(wchar_t const *converter,
                       Object ^value)
{
    auto with = dynamic_cast<WUXD::IValueConverter ^>(Resource(converter));
    return with ? dynamic_cast<T ^>(with->Convert(
                      value, WUXI::TypeName{L"Object", WUXI::TypeKind::Metadata}, nullptr, nullptr))
                : nullptr;
}

} // namespace CallsApp
