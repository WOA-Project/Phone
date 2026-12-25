/*++

Module Name:

    AppInternal.h

Abstract:

    What the sources of the app share.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include "Views.h"
#include "Texts.h"
#include "TypeInfo.h"
#include "Notifications.h"

using namespace Windows::ApplicationModel;
using namespace Windows::ApplicationModel::Activation;

namespace Microsoft
{
namespace UI
{
namespace Xaml
{
namespace Controls
{
//
// In the original this is a part of WinUI with styles for its own controls. The pages only use
// controls of Windows.
//
ref class DEPControlsThemeResources sealed : Windows::UI::Xaml::ResourceDictionary
{
    internal : DEPControlsThemeResources()
    {
    }
};

} // namespace Controls

} // namespace Xaml

} // namespace UI

} // namespace Microsoft
