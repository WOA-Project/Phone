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
// Lays it over the page of the call, which has to be the first child of the grid.
//
void
AddPrompt(winrt::Windows::UI::Xaml::Controls::Grid const &grid,
          winrt::Windows::Foundation::IInspectable const &callModel,
          winrt::Windows::UI::Xaml::Markup::IXamlMetadataProvider const &types);
