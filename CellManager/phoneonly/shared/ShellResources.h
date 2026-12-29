/*++

Module Name:

    ShellResources.h

Abstract:

    Resource manager for the original shell pages in a desktop XAML host.

--*/

#pragma once

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.ApplicationModel.Resources.Core.h>

namespace ShellHost
{
class Resources final
{
public:
    //
    // Construct in the UI apartment before creating the XAML application.
    //
    Resources();

    //
    // Call once after XAML starts, before creating pages or their presenters.
    //
    void Load(PCWSTR map) const;

private:
    winrt::Windows::ApplicationModel::Resources::Core::ResourceManager m_manager{nullptr};
};
}
