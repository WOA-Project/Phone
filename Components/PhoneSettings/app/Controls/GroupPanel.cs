/*++

Module Name:

    GroupPanel.cs

Abstract:

    A group of settings.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Controls.Primitives;
using Windows.UI.Xaml.Media;
using Windows.Foundation;

namespace PhoneSettings;

/// <summary>A group of settings, which takes no space while nothing in it shows anything.</summary>
public sealed partial class GroupPanel : StackPanel
{
    protected override Size MeasureOverride(Size availableSize)
    {
        Size size = base.MeasureOverride(availableSize);
        return size.Height > Padding.Bottom + 0.5 ? size : new Size(size.Width, 0);
    }
}
