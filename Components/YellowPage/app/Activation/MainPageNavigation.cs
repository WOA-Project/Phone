/*++

Module Name:

    MainPageNavigation.cs

Abstract:

    Recover the navigation branches of YellowPageUAP.MainPage. Dialer
    requests wait for Loaded. Secondary tiles use the normal dispatcher
    queue and carry an encoded HY114BasicInfo.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.Foundation;
using Windows.Storage;
using Windows.UI.Core;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.DataModel;
using YellowPageUAP.Views;

namespace YellowPageUAP.Activation;

internal sealed class MainPageNavigation
{
    private const string FirstTimeUse = "FirstTimeUse";

    private readonly Page _page;
    private static int _tappedCount;
    private bool _fromDialer;
    private Uri? _dialerParameter;

    internal MainPageNavigation(Page page)
    {
        _page = page;
    }

    internal void OnNavigatedTo(NavigationEventArgs args)
    {
        if (args.NavigationMode != NavigationMode.New)
        {
            return;
        }

        if (args.Parameter is Uri)
        {
            _fromDialer = true;
            _dialerParameter = args.Parameter as Uri;
        }
        else if (args.Parameter is string)
        {
            string? arguments = args.Parameter as string;
            _ = _page.Dispatcher.RunAsync(
                CoreDispatcherPriority.Normal,
                () => HandlerSecondaryTileLauncher(arguments)
            );
        }
    }

    internal void OnLoaded()
    {
        if (_fromDialer)
        {
            //
            // Clear the pending action before navigating. Loaded can run
            // again on the same page when returning from the search.
            //

            _fromDialer = false;
            _page.Frame.Navigate(typeof(SearchResultPage), _dialerParameter);
            return;
        }

        var values = ApplicationData.Current.LocalSettings.Values;
        values.TryGetValue(FirstTimeUse, out object? seen);

        if (seen == null || !(bool)seen)
        {
            values[FirstTimeUse] = true;
            _page.Frame.Navigate(typeof(FirstTimeUsePage));
        }
    }

    internal static void OnCityNameTapped()
    {
        //
        // The original counter is static. Only the third tap clears
        // FirstTimeUse, even if a different page instance received it.
        //

        if (++_tappedCount == 3)
        {
            ApplicationData.Current.LocalSettings.Values[FirstTimeUse] = false;
        }
    }

    private void HandlerSecondaryTileLauncher(string? arguments)
    {
        if (string.IsNullOrEmpty(arguments))
        {
            return;
        }

        //
        // The launcher's Type lookup is independent of parsing the model.
        // Its failure occurs before any HY114BasicInfo fields are read.
        //

        var decoder = new WwwFormUrlDecoder(arguments);
        string type = decoder.GetFirstValueByName("Type");
        var info = new HY114BasicInfo();
        info.ParseFromUriStr(arguments);

        Type page = type == PoiDetailPageType.HotLine.ToString()
            ? typeof(HotLine_4_DetailPage)
            : typeof(NearbyPOI_4_DetailPage);

        _page.Frame.Navigate(page, info);
    }
}
