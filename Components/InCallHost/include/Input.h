/*++

Module Name:

    Input.h

Abstract:

    Lists and keys of the call pages for the mouse, the keyboard and screen readers.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <winrt/Windows.UI.Xaml.Markup.h>

//
// Once the page is loaded. The provider knows the properties of its controls.
//
void
WireInput(winrt::Windows::UI::Xaml::DependencyObject const &page,
          winrt::Windows::UI::Xaml::Markup::IXamlMetadataProvider const &types);
