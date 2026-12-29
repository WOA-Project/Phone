/*++

Module Name:

    TileTemplateContol.cs

Abstract:

    Connect the original tile template and expose its string bindings.
    The class and resource path retain the spelling in the package.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public sealed partial class TileTemplateContol : UserControl
{

    public TileTemplateContol()
    {
        InitializeComponent();
    }

    public static readonly DependencyProperty GlyphValueProperty = DependencyProperty.Register(
        nameof(GlyphValue),
        typeof(string),
        typeof(TileTemplateContol),
        new PropertyMetadata(string.Empty)
    );

    public string GlyphValue
    {
        get => (string)GetValue(GlyphValueProperty);
        set => SetValue(GlyphValueProperty, value);
    }

    public static readonly DependencyProperty LogoUrlProperty = DependencyProperty.Register(
        nameof(LogoUrl),
        typeof(string),
        typeof(TileTemplateContol),
        new PropertyMetadata(string.Empty)
    );

    public string LogoUrl
    {
        get => (string)GetValue(LogoUrlProperty);
        set => SetValue(LogoUrlProperty, value);
    }

    public static readonly DependencyProperty PoiNameProperty = DependencyProperty.Register(
        nameof(PoiName),
        typeof(string),
        typeof(TileTemplateContol),
        new PropertyMetadata(string.Empty)
    );

    public string PoiName
    {
        get => (string)GetValue(PoiNameProperty);
        set => SetValue(PoiNameProperty, value);
    }

    public static readonly DependencyProperty PhoneNumberProperty = DependencyProperty.Register(
        nameof(PhoneNumber),
        typeof(string),
        typeof(TileTemplateContol),
        new PropertyMetadata(string.Empty)
    );

    public string PhoneNumber
    {
        get => (string)GetValue(PhoneNumberProperty);
        set => SetValue(PhoneNumberProperty, value);
    }

}
