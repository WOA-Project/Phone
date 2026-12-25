/*++

Module Name:

    Prompt.h

Abstract:

    The question of the call window before a call changes to video.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Markup.h>

//
// Puts it into the page of the call.
//
void
AddPrompt(winrt::Windows::UI::Xaml::UIElement const &callPage,
          winrt::Windows::Foundation::IInspectable const &callModel,
          winrt::Windows::UI::Xaml::Markup::IXamlMetadataProvider const &types);
