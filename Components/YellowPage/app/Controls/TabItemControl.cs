/*++

Module Name:

    TabItemControl.cs

Abstract:

    Expose the label and glyph bindings from the original tab template.
    Apply the selected or normal brush to both parts of the template.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Media;

namespace YellowPageUAP.Controls;

public sealed partial class TabItemControl : Control
{
    public static readonly DependencyProperty LabelProperty = DependencyProperty.Register(
        nameof(Label),
        typeof(string),
        typeof(TabItemControl),
        new PropertyMetadata(string.Empty)
    );

    public static readonly DependencyProperty GlyphProperty = DependencyProperty.Register(
        nameof(Glyph),
        typeof(string),
        typeof(TabItemControl),
        new PropertyMetadata(string.Empty)
    );

    private TextBlock? tb;
    private FontIcon? fi;

    private static SolidColorBrush _accentBrush =
        (SolidColorBrush)Application.Current.Resources["YPThemeColorBrush"];

    private static SolidColorBrush _normalBrush =
        (SolidColorBrush)Application.Current.Resources["YPCaptionColorBrush"];

    public TabItemControl()
    {
        DefaultStyleKey = typeof(TabItemControl);
    }

    public string? Label
    {
        get => (string?)GetValue(LabelProperty);
        set => SetValue(LabelProperty, value!);
    }

    public string? Glyph
    {
        get => (string?)GetValue(GlyphProperty);
        set => SetValue(GlyphProperty, value!);
    }

    public void SetSelected()
    {
        SetSelection(true);
    }

    public void SetUnSelected()
    {
        SetSelection(false);
    }

    private void SetSelection(bool selected)
    {
        //
        // A selection can arrive before the template has supplied both
        // children. Retain each successful lookup and retry only a
        // missing part the next time selection changes.
        //

        tb ??= GetTemplateChild("tb") as TextBlock;
        fi ??= GetTemplateChild("fi") as FontIcon;

        if (tb == null || fi == null)
        {
            return;
        }

        var foreground = selected ? _accentBrush : _normalBrush;
        double opacity = selected ? 1.0 : 0.6;

        tb.Foreground = foreground;
        fi.Foreground = foreground;
        tb.Opacity = opacity;
        fi.Opacity = opacity;
    }
}
