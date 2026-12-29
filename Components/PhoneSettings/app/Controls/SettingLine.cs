/*++

Module Name:

    SettingLine.cs

Abstract:

    Parts beside each other.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

namespace CallsSettingsApp;

/// <summary>Parts beside each other. What has no room continues on the next line.</summary>
public sealed partial class SettingLine : Panel
{
    private const double Gap = 8;

    private const double LabelWidth = 168,
        LeastPair = 430;

    /// <summary>A label and its value: the values of all lines start at the same place, or are below the labels in a narrow window.</summary>
    public static readonly DependencyProperty SpreadProperty = DependencyProperty.Register(
        nameof(Spread),
        typeof(bool),
        typeof(SettingLine),
        new PropertyMetadata(false)
    );
    public bool Spread
    {
        get => (bool)GetValue(SpreadProperty);
        set => SetValue(SpreadProperty, value);
    }

    protected override Size MeasureOverride(Size availableSize)
    {
        foreach (UIElement child in Children)
        {
            child.Measure(new Size(availableSize.Width, double.PositiveInfinity));
        }
        if (Spread && Children.Count == 2)
        {
            return PlacePair(availableSize.Width, true, null);
        }
        Size size = Place(availableSize.Width, null);
        return Spread && !double.IsInfinity(availableSize.Width)
            ? new Size(availableSize.Width, size.Height)
            : size;
    }

    protected override Size ArrangeOverride(Size finalSize)
    {
        if (Spread && Children.Count == 2)
        {
            PlacePair(finalSize.Width, false, (child, place) => child.Arrange(place));
        }
        else
        {
            Place(finalSize.Width, (child, place) => child.Arrange(place));
        }
        return finalSize;
    }

    private Size PlacePair(double width, bool measure, Action<UIElement, Rect>? arrange)
    {
        UIElement label = Children[0],
            value = Children[1];
        if (double.IsInfinity(width))
        {
            return new Size(
                label.DesiredSize.Width + Gap + value.DesiredSize.Width,
                Math.Max(label.DesiredSize.Height, value.DesiredSize.Height)
            );
        }
        bool below = width < LeastPair - 0.5;
        double start = below
            ? 0
            : Math.Max(LabelWidth, Math.Min(label.DesiredSize.Width + 24, width / 2));
        if (measure && !below)
        {
            label.Measure(new Size(Math.Max(0, start - 8), double.PositiveInfinity));
            value.Measure(new Size(width - start, double.PositiveInfinity));
        }
        double y = below ? label.DesiredSize.Height + 6 : 0;
        arrange?.Invoke(label, new Rect(0, 0, below ? width : start - 8, label.DesiredSize.Height));
        arrange?.Invoke(value, new Rect(start, y, width - start, value.DesiredSize.Height));
        return new Size(width, Math.Max(label.DesiredSize.Height, y + value.DesiredSize.Height));
    }

    private Size Place(double width, Action<UIElement, Rect>? arrange)
    {
        double x = 0,
            y = 0,
            line = 0,
            needed = 0;
        var row = new List<UIElement>();
        void End(bool last)
        {
            double at = 0;
            foreach (UIElement child in row)
            {
                double wide = Math.Min(child.DesiredSize.Width, width);
                if (last && Spread && row.Count > 1 && child == row[^1])
                {
                    at = Math.Max(at, width - wide);
                }
                arrange?.Invoke(
                    child,
                    new Rect(
                        at,
                        y + (line - child.DesiredSize.Height) / 2,
                        wide,
                        child.DesiredSize.Height
                    )
                );
                at += wide + Gap;
            }
            row.Clear();
        }
        foreach (UIElement child in Children)
        {
            if (child.Visibility == Visibility.Collapsed)
            {
                arrange?.Invoke(child, default);
                continue;
            }
            double wide = Math.Min(child.DesiredSize.Width, width);
            if (row.Count > 0 && x + wide > width + 0.5)
            {
                End(false);
                y += line;
                x = line = 0;
            }
            row.Add(child);
            line = Math.Max(line, child.DesiredSize.Height);
            needed = Math.Max(needed, x + wide);
            x += wide + Gap;
        }
        End(true);
        return new Size(needed, y + line);
    }
}
