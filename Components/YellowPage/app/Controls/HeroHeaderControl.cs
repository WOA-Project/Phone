/*++

Module Name:

    HeroHeaderControl.cs

Abstract:

    Connect the original point of interest header and expose its nested
    tile control to the pages that create secondary tiles.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public sealed partial class HeroHeaderControl : UserControl
{

    public HeroHeaderControl()
    {
        InitializeComponent();
    }

    public static readonly DependencyProperty GlyphValueProperty = DependencyProperty.Register(
        nameof(GlyphValue),
        typeof(string),
        typeof(HeroHeaderControl),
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
        typeof(HeroHeaderControl),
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
        typeof(HeroHeaderControl),
        new PropertyMetadata(string.Empty)
    );

    public string PoiName
    {
        get => (string)GetValue(PoiNameProperty);
        set => SetValue(PoiNameProperty, value);
    }

    public static readonly DependencyProperty PoiClass1Property = DependencyProperty.Register(
        nameof(PoiClass1),
        typeof(string),
        typeof(HeroHeaderControl),
        new PropertyMetadata(string.Empty)
    );

    public string PoiClass1
    {
        get => (string)GetValue(PoiClass1Property);
        set => SetValue(PoiClass1Property, value);
    }

    public static readonly DependencyProperty PoiClass2Property = DependencyProperty.Register(
        nameof(PoiClass2),
        typeof(string),
        typeof(HeroHeaderControl),
        new PropertyMetadata(string.Empty)
    );

    public string PoiClass2
    {
        get => (string)GetValue(PoiClass2Property);
        set => SetValue(PoiClass2Property, value);
    }

    public static readonly DependencyProperty PhoneNumberProperty = DependencyProperty.Register(
        nameof(PhoneNumber),
        typeof(string),
        typeof(HeroHeaderControl),
        new PropertyMetadata(string.Empty)
    );

    public string PhoneNumber
    {
        get => (string)GetValue(PhoneNumberProperty);
        set => SetValue(PhoneNumberProperty, value);
    }

    public UIElement LogoUIElement => tile_control;

}
