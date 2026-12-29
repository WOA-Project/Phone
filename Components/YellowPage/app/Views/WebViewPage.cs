/*++

Module Name:

    WebViewPage.cs

Abstract:

    Load the packaged Nearby Numbers WebView page. Give browser history
    precedence over the page stack and handle the original SMS links.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using CommonLibrary;
using Windows.System;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;

namespace YellowPageUAP.Views;

public sealed partial class WebViewPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();
    private string? _url;


    public WebViewPage()
    {
        InitializeComponent();

        navigationHelper = new WebViewNavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    private void navigationHelper_LoadState(object sender, LoadStateEventArgs args)
    {
        if (args.NavigationParameter is string url)
        {
            _url = url;
            LoadUrl();
        }
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs args)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedTo(args);
        ((App)Application.Current).NavigatedToPage(GetType(), args.NavigationMode.ToString());
    }

    protected override void OnNavigatedFrom(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedFrom(args);
    }

    private void LoadUrl()
    {
        if (Uri.IsWellFormedUriString(_url, UriKind.Absolute))
        {
            HelpFunctions.ShowProgressBar(pb);
            webview.Navigate(new Uri(_url!));
        }
    }

    private void Webview_UnsupportedUriSchemeIdentified(
        WebView sender,
        WebViewUnsupportedUriSchemeIdentifiedEventArgs args
    )
    {
        if (args.Uri.Scheme == "sms")
        {
            args.Handled = true;

            //
            // The original uses the second segment of the escaped query
            // regardless of the parameter name.
            //

            string[] parts = args.Uri.Query.Split('=');
            string address = string.Format(
                "ms-chat:?Addresses={0}&Body={1}",
                args.Uri.AbsolutePath,
                parts[1]
            );

            _ = Launcher.LaunchUriAsync(new Uri(address));
        }
    }

    //
    // The original handler uses AsyncVoidMethodBuilder without a suspension
    // point. Preserve its synchronization context and exception dispatch.
    //

#pragma warning disable CS1998
    private async void webview_NavigationCompleted(
        WebView sender,
        WebViewNavigationCompletedEventArgs args
    )
    {
        if (args.IsSuccess)
        {
            lv_Header.Visibility = Visibility.Collapsed;
            webview.Visibility = Visibility.Visible;
        }
        else
        {
            lv_Header.Visibility = Visibility.Visible;
            webview.Visibility = Visibility.Collapsed;
        }

        HelpFunctions.HideProgressBar(pb);
    }
#pragma warning restore CS1998


    private class WebViewNavigationHelper : NavigationHelper
    {
        private readonly WebViewPage _page;

        public WebViewNavigationHelper(WebViewPage page)
            : base(page)
        {
            _page = page;
        }

        public override void GoBack()
        {
            if (_page.webview.CanGoBack)
            {
                _page.webview.GoBack();
            }
            else
            {
                base.GoBack();
            }
        }

        public override bool CanGoBack()
        {
            return _page.webview.CanGoBack || base.CanGoBack();
        }
    }
}
