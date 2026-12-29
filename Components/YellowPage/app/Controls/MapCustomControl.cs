/*++

Module Name:

    MapCustomControl.cs

Abstract:

    Connect the original YellowPage map, tap overlay and size buttons.
    Show the selected point and pass the current map view to Maps.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Net;
using Windows.Devices.Geolocation;
using Windows.Foundation;
using Windows.System;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Automation.Peers;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Controls.Maps;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Shapes;
using YellowPageUAP.Common;

namespace YellowPageUAP.Controls;

public sealed partial class MapCustomControl : UserControl
{
    private bool _isSmallMap = true;
    private Geopoint? _center;
    private bool _isMapLoaded;
    private MyLocationOnMapControl _fence = null!;


    //
    // The host may supply its own Maps configuration before loading the page.
    //

    internal static string? MapServiceToken { private get; set; }

    public MapCustomControl()
    {
        InitializeComponent();
        PointName = PackageStrings.GetString("YPMapControl_DefaultPointName");

        if (MapServiceToken is string token)
        {
            map.MapServiceToken = token;
        }
    }

    public string PointName { get; set; }

    public void ShowMyLocation(double lat, double lng)
    {
        _fence = new MyLocationOnMapControl();
    }

    public void SetCenter(double lat, double lng)
    {
        _center = CreateGeopoint(lat, lng);
        map.Center = _center;

        if (_isMapLoaded)
        {
            ShowIcon();
        }
    }

    private static Geopoint CreateGeopoint(double lat, double lng)
    {
        return new Geopoint(new BasicGeoposition
        {
            Latitude = lat,
            Longitude = lng
        });
    }

    private void map_Loaded(object sender, RoutedEventArgs e)
    {
        _isMapLoaded = true;

        if (_center != null)
        {
            ShowIcon();
        }
    }

    private void ShowIcon()
    {
        var icon = new MapIcon
        {
            Location = map.Center,
            NormalizedAnchorPoint = new Point(0.5, 1)
        };

        map.MapElements.Add(icon);
    }

    private void map_ZoomLevelChanged(MapControl sender, object args)
    {
        _fence.SetMapLevel((int)map.ZoomLevel);
    }

    private async void rect_Tapped(object sender, TappedRoutedEventArgs e)
    {
        string address = string.Format(
            "bingmaps:?collection=point.{0}_{1}_{3}&cp={0}~{1}&lvl={2}",
            map.Center.Position.Latitude,
            map.Center.Position.Longitude,
            map.ZoomLevel,
            WebUtility.UrlEncode(PointName)
        );

        await Launcher.LaunchUriAsync(new Uri(address));
    }

    internal void MapTappedInternal()
    {
        rect_Tapped(map, new TappedRoutedEventArgs());
    }

    protected override AutomationPeer OnCreateAutomationPeer()
    {
        return new MapCustomControlAutomationPeer(this);
    }

    private void MapZoomButtonControl_Click(object sender, RoutedEventArgs e)
    {
        if (_isSmallMap)
        {
            map.Height = 320;
            rect.Visibility = Visibility.Collapsed;
            _isSmallMap = !_isSmallMap;

            ZoomInButton.Visibility = Visibility.Visible;
            ZoomOutButton.Visibility = Visibility.Collapsed;
            ZoomInButton.Focus(FocusState.Programmatic);
        }
        else
        {
            map.Height = 140;
            rect.Visibility = Visibility.Visible;
            _isSmallMap = !_isSmallMap;

            ZoomInButton.Visibility = Visibility.Collapsed;
            ZoomOutButton.Visibility = Visibility.Visible;
            ZoomOutButton.Focus(FocusState.Programmatic);
        }

        map.Center = _center!;
    }

}
