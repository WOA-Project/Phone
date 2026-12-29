/*++

Module Name:

    UserControls.cs

Abstract:

    Bind the original YellowPage control types to their compiled XAML.
    Five controls share a connector that sets only the loaded flag.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Controls.Primitives;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

internal static class ComponentLoader
{
    internal static void Load(FrameworkElement control, ref bool loaded, string path)
    {
        if (loaded)
        {
            return;
        }

        loaded = true;
        Application.LoadComponent(control, new Uri(path), ComponentResourceLocation.Application);
    }
}

public sealed partial class FirstTimeUseControl_0 : UserControl
{

    public FirstTimeUseControl_0()
    {
        InitializeComponent();
    }

}

public sealed partial class FirstTimeUseControl_1 : UserControl
{

    public FirstTimeUseControl_1()
    {
        InitializeComponent();
    }

}

public sealed partial class FirstTimeUseControl_2 : UserControl
{

    public FirstTimeUseControl_2()
    {
        InitializeComponent();
    }

}

public sealed partial class NearbyPOI_2_ListItemControl : UserControl
{

    public NearbyPOI_2_ListItemControl()
    {
        InitializeComponent();
    }

}

public sealed partial class PoweredByControl : UserControl
{

    public PoweredByControl()
    {
        InitializeComponent();
    }

}
