/*++

Module Name:

    GroupPanel.cs

Abstract:

    A group of settings.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

namespace CallsSettingsApp;

/// <summary>A group of settings, which takes no space while nothing in it shows anything.</summary>
public sealed partial class GroupPanel : StackPanel
{
    protected override Size MeasureOverride(Size availableSize)
    {
        Size size = base.MeasureOverride(availableSize);
        return size.Height > Padding.Bottom + 0.5 ? size : new Size(size.Width, 0);
    }
}
