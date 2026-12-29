/*++

Module Name:

    PageTitleControl.cs

Abstract:

    Connect the original Nearby Numbers page title to its text property,
    progress indicator and embedded search control.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;

namespace YellowPageUAP.Controls;

public partial class PageTitleControl : UserControl
{
    public static readonly DependencyProperty TitleTextProperty = DependencyProperty.Register(
        nameof(TitleText),
        typeof(string),
        typeof(PageTitleControl),
        new PropertyMetadata(string.Empty)
    );


    public PageTitleControl()
    {
        InitializeComponent();
    }

    public string TitleText
    {
        get => (string)GetValue(TitleTextProperty);
        set => SetValue(TitleTextProperty, value);
    }

    public void ShowProgressRing(bool show)
    {
        pb.IsIndeterminate = show;
        pb.Visibility = show ? Visibility.Visible : Visibility.Collapsed;
    }

}
