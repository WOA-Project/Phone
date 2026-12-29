/*++

Module Name:

    SwitchLayout.cs

Abstract:

    Moves the parts of a switch for the look of Windows 11.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Controls.Primitives;
using Windows.UI.Xaml.Media;
using Windows.Foundation;

namespace PhoneSettings;

/// <summary>For a switch in the look of Windows 11: its text at the left end, and the switch at the right end after "On" or "Off".</summary>
public static class SwitchLayout
{
    public static readonly DependencyProperty AtEndProperty = DependencyProperty.RegisterAttached(
        "AtEnd",
        typeof(bool),
        typeof(SwitchLayout),
        new PropertyMetadata(false, (target, _) =>
            ((ToggleSwitch)target).SizeChanged += (sender, _) => Move((ToggleSwitch)sender)
        )
    ); // comes when it is shown the first time

    public static bool GetAtEnd(DependencyObject target) => (bool)target.GetValue(AtEndProperty);

    public static void SetAtEnd(DependencyObject target, bool value) =>
        target.SetValue(AtEndProperty, value);

    /// <summary>What the switch and its "On" or "Off" take at the right end.</summary>
    internal const double Room = 104;

    /// <summary>The template of a switch leaves this much beside it at the right end.</summary>
    internal const double Beside = 8;

    internal static double TextHeight(ToggleSwitch target) =>
        Find(target, "HeaderContentPresenter")?.DesiredSize.Height ?? 19;

    /// <summary>Where the text of the switch starts if there is more text below it. NaN: in the middle.</summary>
    internal static void SetTextTop(ToggleSwitch target, double top)
    {
        if (Find(target, "HeaderContentPresenter") is not { } header)
        {
            return;
        }
        bool middle = double.IsNaN(top);
        VerticalAlignment alignment = middle ? VerticalAlignment.Center : VerticalAlignment.Top;
        if (header.VerticalAlignment != alignment)
        {
            header.VerticalAlignment = alignment;
        }
        // Moved, not laid out: this runs during the layout.
        if (header.RenderTransform is TranslateTransform move)
        {
            move.Y = middle ? 0 : top;
        }
        else
        {
            header.RenderTransform = new TranslateTransform { Y = middle ? 0 : top };
        }
    }

    private static void Move(ToggleSwitch target)
    {
        if (Find(target, "HeaderContentPresenter") is { } header)
        {
            Grid.SetRowSpan(header, 2);
            header.Margin = new Thickness(0, 0, Room + Beside, 0);
        }
        if (Find(target, "SwitchAreaGrid")?.Parent is not Grid area)
        {
            return;
        }
        Grid.SetRow(area, 0);
        Grid.SetRowSpan(area, 2);
        area.HorizontalAlignment = HorizontalAlignment.Right;
        area.VerticalAlignment = VerticalAlignment.Center;
        (VisualTreeHelper.GetParent(target) as SettingRow)?.InvalidateMeasure();
        foreach (FrameworkElement part in area.Children.OfType<FrameworkElement>())
        {
            if (part is ContentPresenter)
            {
                Grid.SetColumn(part, 0);
            }
            else if (part.Name is "OuterBorder" or "SwitchKnobBounds" or "SwitchKnob")
            {
                Grid.SetColumn(part, 2);
            }
        }
    }

    private static FrameworkElement? Find(DependencyObject parent, string name)
    {
        for (int i = 0; i < VisualTreeHelper.GetChildrenCount(parent); i++)
        {
            DependencyObject child = VisualTreeHelper.GetChild(parent, i);
            if (
                (
                    child is FrameworkElement { } element && element.Name == name
                        ? element
                        : Find(child, name)
                ) is
                { } found
            )
            {
                return found;
            }
        }
        return null;
    }
}
