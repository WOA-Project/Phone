/*++

Module Name:

    SettingColumn.cs

Abstract:

    The parts of a page below each other.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

namespace CallsSettingsApp;

/// <summary>The parts of a page below each other. Boxes and lists have a preferred width and get narrower with the window.</summary>
public partial class SettingColumn : Grid
{
    public static readonly DependencyProperty WideProperty = DependencyProperty.RegisterAttached(
        "Wide",
        typeof(double),
        typeof(SettingColumn),
        new PropertyMetadata(double.NaN)
    );

    public static double GetWide(DependencyObject target) => (double)target.GetValue(WideProperty);

    /// <summary>The preferred width of a box, which a list may exceed if its entries are longer.</summary>
    public static void SetWide(DependencyObject target, double value) =>
        target.SetValue(WideProperty, value);

    /// <summary>The small ring of a setting is beside what is above it.</summary>
    private static bool IsBeside(UIElement child) => child is ProgressRing { Width: 20 };

    private protected static double WidthOf(UIElement child, double available)
    {
        double wide = GetWide(child);
        if (double.IsNaN(wide))
        {
            return child is FrameworkElement { HorizontalAlignment: HorizontalAlignment.Stretch }
                ? available
                : Math.Min(child.DesiredSize.Width, available);
        }
        return Math.Min(
            available,
            child is ComboBox ? Math.Max(wide, child.DesiredSize.Width) : wide
        );
    }

    private protected Size Inner(Size size) =>
        new(
            Math.Max(
                0,
                size.Width
                    - Padding.Left
                    - Padding.Right
                    - BorderThickness.Left
                    - BorderThickness.Right
            ),
            Math.Max(
                0,
                size.Height
                    - Padding.Top
                    - Padding.Bottom
                    - BorderThickness.Top
                    - BorderThickness.Bottom
            )
        );

    private protected Size Outer(double width, double height) =>
        new(
            width + Padding.Left + Padding.Right + BorderThickness.Left + BorderThickness.Right,
            height + Padding.Top + Padding.Bottom + BorderThickness.Top + BorderThickness.Bottom
        );

    private protected Point Origin =>
        new(Padding.Left + BorderThickness.Left, Padding.Top + BorderThickness.Top);

    protected override Size MeasureOverride(Size availableSize)
    {
        double width = Inner(availableSize).Width,
            needed = 0,
            height = 0;
        foreach (UIElement child in Children)
        {
            child.Measure(new Size(width, double.PositiveInfinity));
            if (IsBeside(child))
            {
                continue;
            }
            needed = Math.Max(needed, WidthOf(child, child.DesiredSize.Width));
            height += child.DesiredSize.Height;
        }
        return Outer(Math.Min(needed, width), height);
    }

    protected override Size ArrangeOverride(Size finalSize)
    {
        double width = Inner(finalSize).Width,
            y = Origin.Y;
        Rect above = default;
        foreach (UIElement child in Children)
        {
            if (IsBeside(child))
            {
                child.Arrange(
                    new Rect(
                        Math.Min(above.Right + 8, Origin.X + width - child.DesiredSize.Width),
                        above.Top,
                        child.DesiredSize.Width,
                        above.Height
                    )
                );
                continue;
            }
            above = new Rect(Origin.X, y, WidthOf(child, width), child.DesiredSize.Height);
            child.Arrange(above);
            y += above.Height;
        }
        return finalSize;
    }
}
