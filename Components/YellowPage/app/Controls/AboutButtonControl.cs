/*++

Module Name:

    AboutButtonControl.cs

Abstract:

    Bind the original hyperlink and navigate the current window's frame
    to the Nearby Numbers About page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using YellowPageUAP.Views;

namespace YellowPageUAP.Controls;

public sealed partial class AboutButtonControl : UserControl
{

    public AboutButtonControl()
    {
        InitializeComponent();
    }


    private void Button_Click(object sender, RoutedEventArgs args)
    {
        var frame = Window.Current.Content as Frame;
        frame!.Navigate(typeof(AboutPage));
    }
}
