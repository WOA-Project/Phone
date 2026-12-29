/*++

Module Name:

    AddressControl.cs

Abstract:

    Supply the dependency properties and named elements used by the
    original YellowPage address and distance bindings.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public sealed partial class AddressControl : UserControl
{
    public static readonly DependencyProperty AddressProperty = DependencyProperty.Register(
        nameof(Address),
        typeof(string),
        typeof(AddressControl),
        new PropertyMetadata(string.Empty)
    );

    public static readonly DependencyProperty DistanceProperty = DependencyProperty.Register(
        nameof(Distance),
        typeof(double),
        typeof(AddressControl),
        new PropertyMetadata(0.0, OnDistanceChanged)
    );

    public static readonly DependencyProperty IsDistanceShownProperty = DependencyProperty.Register(
        nameof(IsDistanceShown),
        typeof(bool),
        typeof(AddressControl),
        new PropertyMetadata(false)
    );


    public AddressControl()
    {
        InitializeComponent();
    }

    public string? Address
    {
        get => (string?)GetValue(AddressProperty);
        set => SetValue(AddressProperty, value!);
    }

    public double Distance
    {
        get => (double)GetValue(DistanceProperty)!;
        set => SetValue(DistanceProperty, value);
    }

    public bool IsDistanceShown
    {
        get => (bool)GetValue(IsDistanceShownProperty)!;
        set => SetValue(IsDistanceShownProperty, value);
    }

    private static void OnDistanceChanged(
        DependencyObject sender,
        DependencyPropertyChangedEventArgs args
    )
    {
        //
        // The visibility check is independent of the minimum distance
        // used by DistanceConverter to produce a nonempty label.
        //

        if (sender is AddressControl control)
        {
            control.IsDistanceShown = (double)args.NewValue! != 0.0;
        }
    }

}
