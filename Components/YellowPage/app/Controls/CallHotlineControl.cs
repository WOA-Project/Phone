/*++

Module Name:

    CallHotlineControl.cs

Abstract:

    Bind the original hotline button to its telephone number and
    notify the detail page when the button is pressed.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public sealed partial class CallHotlineControl : UserControl
{
    public delegate void CallButtonClick();

    public event CallButtonClick? OnButtonClick;

    public static readonly DependencyProperty TelNumberProperty = DependencyProperty.Register(
        nameof(TelNumber),
        typeof(string),
        typeof(CallHotlineControl),
        new PropertyMetadata(string.Empty)
    );


    public CallHotlineControl()
    {
        InitializeComponent();
    }

    public string? TelNumber
    {
        get => (string?)GetValue(TelNumberProperty);
        set => SetValue(TelNumberProperty, value!);
    }

    private void Button_Click(object sender, RoutedEventArgs args)
    {
        OnButtonClick?.Invoke();
    }

}
