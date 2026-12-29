/*++

Module Name:

    PortalIconsControl.cs

Abstract:

    Connect the original website and Weibo buttons on a hotline
    detail page to the portal links in its data context.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.System;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.Controls;

public sealed partial class PortalIconsControl : UserControl
{
    private bool _initialized;
    private HY114OtherInfo? _info;

    public PortalIconsControl()
    {
        InitializeComponent();
        DataContextChanged += PortalIconsControl_DataContextChanged;
    }

    private void PortalIconsControl_DataContextChanged(
        FrameworkElement sender,
        DataContextChangedEventArgs args
    )
    {
        //
        // The first valid record determines visibility. Subsequent
        // changes still replace the record read by the click handlers.
        //

        _info = DataContext as HY114OtherInfo;

        if (_info == null || _initialized)
        {
            return;
        }

        _initialized = true;
        int hidden = 0;

        if (string.IsNullOrEmpty(_info.Url))
        {
            img_Web!.Visibility = Visibility.Collapsed;
            hidden++;
        }

        if (string.IsNullOrEmpty(_info.Weibo))
        {
            img_Weibo!.Visibility = Visibility.Collapsed;
            hidden++;
        }

        ctrl!.Visibility = hidden == 2 ? Visibility.Collapsed : Visibility.Visible;
    }

    private async void Button_Click_Web(object sender, RoutedEventArgs args)
    {
        string? url = _info!.Url;

        if (!url!.StartsWith("http", StringComparison.OrdinalIgnoreCase))
        {
            url = "http://" + _info.Url;
        }

        if (Uri.IsWellFormedUriString(url, UriKind.Absolute))
        {
            await Launcher.LaunchUriAsync(new Uri(url));
        }
    }

    private async void Button_Click_Weibo(object sender, RoutedEventArgs args)
    {
        string? url = _info!.Weibo;

        //
        // The original handler tests the website prefix for both links.
        //

        if (!_info.Url!.StartsWith("http", StringComparison.OrdinalIgnoreCase))
        {
            url = "http://" + _info.Weibo;
        }

        if (Uri.IsWellFormedUriString(url, UriKind.Absolute))
        {
            await Launcher.LaunchUriAsync(new Uri(url!));
        }
    }

}
