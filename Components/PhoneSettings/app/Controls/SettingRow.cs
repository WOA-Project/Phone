/*++

Module Name:

    SettingRow.cs

Abstract:

    One setting, as a column or as a card of Windows 11.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

namespace CallsSettingsApp;

/// <summary>
/// One setting. As a column it looks like in the original pages. With Beside, set by the look of Windows 11, the texts
/// are on the left and the control is on the right, or below them if there is no room.
/// </summary>
public sealed partial class SettingRow : SettingColumn
{
    private const double Gap = 16,
        LeastText = 160;
    private readonly List<(UIElement Child, Rect Place)> places = [];
    private double placedWidth = double.NaN,
        placedHeight;

    public static readonly DependencyProperty BesideProperty = DependencyProperty.Register(
        nameof(Beside),
        typeof(bool),
        typeof(SettingRow),
        new PropertyMetadata(false, (target, _) => ((SettingRow)target).InvalidateMeasure())
    );
    public bool Beside
    {
        get => (bool)GetValue(BesideProperty);
        set => SetValue(BesideProperty, value);
    }

    /// <summary>The icon at the left end of the card, only in the look of Windows 11.</summary>
    public static readonly DependencyProperty IconProperty = DependencyProperty.Register(
        nameof(Icon),
        typeof(string),
        typeof(SettingRow),
        new PropertyMetadata("", (target, _) => ((SettingRow)target).PutIcon())
    );
    public string Icon
    {
        get => (string)GetValue(IconProperty);
        set => SetValue(IconProperty, value);
    }

    private const double IconRoom = 24 + 18;
    private FontIcon? icon;

    private void PutIcon()
    {
        if (!Appearance.IsWindows11)
        {
            return;
        }
        if (icon == null)
        {
            icon = new FontIcon { Style = Appearance.Style("TileIcon") };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetAccessibilityView(
                icon,
                Microsoft.UI.Xaml.Automation.Peers.AccessibilityView.Raw
            );
            Children.Add(icon);
            Loaded += (_, _) =>
            {
                foreach (ToggleSwitch toggle in Children.OfType<ToggleSwitch>())
                {
                    toggle.IsEnabledChanged += (_, _) => ShowState(toggle);
                    ShowState(toggle);
                }
            };
        }
        icon.Glyph = Icon;
    }

    /// <summary>The icon beside a switch that is off limits is as pale as its text.</summary>
    private void ShowState(ToggleSwitch toggle) => icon!.Opacity = toggle.IsEnabled ? 1 : 0.36;

    private static bool IsControl(UIElement child) =>
        child
            is ButtonBase
                and not HyperlinkButton
                or ComboBox
                or TextBox
                or PasswordBox
                or ProgressRing
        || child is SettingLine { Children: [Button, ..] };

    /// <summary>The space below a part is for columns.</summary>
    private static double HeightOf(UIElement child) =>
        Math.Max(
            0,
            child.DesiredSize.Height
                - ((FrameworkElement)child).Margin.Bottom
                - (
                    child is SettingLine { Spread: false, Children: [TextBlock text, ..] }
                        ? text.Margin.Bottom
                        : 0
                )
        );

    protected override Size MeasureOverride(Size availableSize) =>
        Beside ? MeasureCard(availableSize) : base.MeasureOverride(availableSize);

    protected override Size ArrangeOverride(Size finalSize)
    {
        if (!Beside)
        {
            return base.ArrangeOverride(finalSize);
        }
        if (IsBare)
        {
            if (Math.Abs(finalSize.Width - placedWidth) >= 1)
            {
                Place(finalSize.Width, false);
            }
            foreach ((UIElement child, Rect place) in places)
            {
                child.Arrange(place with { Y = place.Y + BareGap });
            }
            return finalSize;
        }
        Size inner = Inner(finalSize);
        // The widths often differ by a fraction, because positions are rounded to the pixels of the display.
        double height = Math.Abs(inner.Width - placedWidth) < 1
                ? placedHeight
                : Place(inner.Width, false),
            top = Origin.Y + Math.Max(0, (inner.Height - height) / 2);
        foreach ((UIElement child, Rect place) in places)
        {
            child.Arrange(new Rect(Origin.X + place.X, top + place.Y, place.Width, place.Height));
        }
        return finalSize;
    }

    private TextBlock? promoted;

    /// <summary>The only text beside a button is its title, also where the original page has it in small letters.</summary>
    private void Promote(TextBlock? text)
    {
        if (promoted == text)
        {
            return;
        }
        if (promoted != null)
        {
            promoted.Style = Appearance.Style("PageText");
        }
        if (text != null)
        {
            text.Style = Appearance.Style("LabelText");
        }
        promoted = text;
    }

    private List<UIElement> Shown =>
        Children
            .Where(child =>
                child != icon
                && child.Visibility == Visibility.Visible
                && child is not TextBlock { Text: "" }
            )
            .ToList();

    /// <summary>Buttons without any text have no card around them.</summary>
    private bool IsBare =>
        Beside && Shown is { Count: > 0 } shown && shown.All(child => child is Button);

    private const double Least = 69,
        BareGap = 5;

    private Size MeasureCard(Size availableSize)
    {
        double height;
        if (IsBare)
        {
            Background = BorderBrush = Clear;
            height = Place(availableSize.Width, true) + 2 * BareGap;
            return new Size(availableSize.Width, height);
        }
        if (ReferenceEquals(Background, Clear))
        {
            ClearValue(BackgroundProperty);
            ClearValue(BorderBrushProperty);
        }
        Size inner = Inner(availableSize);
        Size size = Outer(inner.Width, Place(inner.Width, true));
        return new Size(size.Width, Math.Max(size.Height, Least));
    }

    private readonly Brush Clear = new SolidColorBrush(Microsoft.UI.Colors.Transparent);

    /// <summary>Decides where everything goes in this width and returns the height.</summary>
    /// <param name="measure">Not while arranging: a child that gets another size then makes the layout start again, without end.</param>
    private double Place(double width, bool measure)
    {
        placedWidth = width;
        if (icon == null || Icon.Length == 0)
        {
            return placedHeight = PlaceAll(width, measure);
        }
        if (measure)
        {
            icon.Measure(new Size(24, double.PositiveInfinity));
        }
        bool shown = !IsBare;
        double left = shown ? IconRoom : 0;
        placedHeight = PlaceAll(Math.Max(0, width - left), measure);
        for (int i = 0; i < places.Count; i++)
        {
            if (places[i].Place.Width > 0)
            {
                places[i] = (
                    places[i].Child,
                    places[i].Place with
                    {
                        X = places[i].Place.X + left,
                    }
                );
            }
        }
        places.Add((icon, shown ? new Rect(0, 0, 24, placedHeight) : default));
        return placedHeight;
    }

    private double PlaceAll(double width, bool measure)
    {
        places.Clear();
        List<UIElement> shown = Shown;
        foreach (UIElement child in Children.Except(shown))
        {
            if (child == icon && Icon.Length != 0)
            {
                continue;
            }
            if (measure)
            {
                child.Measure(new Size(width, double.PositiveInfinity));
            }
            places.Add((child, default));
        }
        var controls = shown.Where(IsControl).ToList();
        var texts = shown.Except(controls).ToList();
        if (measure)
        {
            foreach (UIElement child in controls)
            {
                child.Measure(new Size(width, double.PositiveInfinity));
            }
        }
        double right = controls.Sum(child => WidthOf(child, width) + 8) - 8;
        // A line of its own for the controls when they would leave too little for the text. A switch has its text itself.
        bool own = controls.Count == 0 || texts.Count == 0 || right + Gap + LeastText > width;
        if (texts.Any(child => child is ToggleSwitch))
        {
            own = right + Gap + LeastText > width;
        }
        double left = own ? width : Math.Max(0, width - right - Gap),
            y = 0;
        // The title comes first, whatever the order on the original page is. A switch has it itself.
        var toggle = texts.FirstOrDefault(child => child is ToggleSwitch) as ToggleSwitch;
        UIElement? title = toggle
            ?? texts.FirstOrDefault(child =>
                child != promoted
                && child is not TextBlock { FontSize: < 14 } and not HyperlinkButton
            );
        if (title != null)
        {
            texts.Remove(title);
            texts.Insert(0, title);
        }
        if (measure)
        {
            Promote(
                title == null && controls.Count > 0
                    ? texts.OfType<TextBlock>().FirstOrDefault()
                    : null
            );
        }
        if (toggle != null && texts.Count > 1)
        {
            if (measure)
            {
                toggle.Measure(new Size(left, double.PositiveInfinity));
            }
            double beside = Math.Max(0, left - SwitchLayout.Room); // the pane is still beside the page for a moment when the window gets narrow
            y = SwitchLayout.TextHeight(toggle);
            foreach (UIElement child in texts.Skip(1))
            {
                if (measure)
                {
                    child.Measure(new Size(beside, double.PositiveInfinity));
                }
                places.Add(
                    (child, new Rect(0, y, WidthOf(child, beside), child.DesiredSize.Height))
                );
                y += HeightOf(child);
            }
            // The switch is in the middle of all lines, and its text at the top.
            double most = Math.Max(y, 40),
                below = (most - y) / 2;
            for (int i = 0; i < places.Count; i++)
            {
                if (places[i].Place.Height > 0)
                {
                    places[i] = (
                        places[i].Child,
                        places[i].Place with
                        {
                            Y = places[i].Place.Y + below,
                        }
                    );
                }
            }
            places.Add((toggle, new Rect(0, 0, left + SwitchLayout.Beside, most)));
            SwitchLayout.SetTextTop(toggle, below);
            y = most;
        }
        else
        {
            if (toggle != null)
            {
                SwitchLayout.SetTextTop(toggle, double.NaN);
            }
            foreach (UIElement child in texts)
            {
                if (measure)
                {
                    child.Measure(new Size(left, double.PositiveInfinity));
                }
                places.Add(
                    (
                        child,
                        new Rect(
                            0,
                            y,
                            WidthOf(child, left) + (child == toggle ? SwitchLayout.Beside : 0),
                            child.DesiredSize.Height
                        )
                    )
                );
                y += HeightOf(child);
            }
        }
        if (controls.Count == 0)
        {
            return y;
        }
        if (!own)
        {
            // Beside a long list, the button is at the top.
            double high = controls.Max(HeightOf),
                all = Math.Max(y, high),
                x = width - right,
                middle = y > 120 ? high : all;
            for (int i = 0; i < places.Count; i++)
            {
                if (places[i].Place.Height > 0)
                {
                    places[i] = (
                        places[i].Child,
                        places[i].Place with
                        {
                            Y = places[i].Place.Y + (all - y) / 2,
                        }
                    );
                }
            }
            foreach (UIElement child in controls)
            {
                double wide = WidthOf(child, width);
                places.Add(
                    (
                        child,
                        new Rect(x, (middle - HeightOf(child)) / 2, wide, child.DesiredSize.Height)
                    )
                );
                x += wide + 8;
            }
            return all;
        }
        if (texts.Count > 0)
        {
            y += 8;
        }
        double line = 0,
            at = 0;
        foreach (UIElement child in controls)
        {
            double wide = WidthOf(child, width);
            if (at > 0 && at + wide > width)
            {
                y += line + 8;
                at = line = 0;
            }
            places.Add((child, new Rect(at, y, wide, child.DesiredSize.Height)));
            at += wide + 8;
            line = Math.Max(line, HeightOf(child));
        }
        return y + line;
    }
}
