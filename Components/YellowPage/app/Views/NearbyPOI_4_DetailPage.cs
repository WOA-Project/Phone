/*++

Module Name:

    NearbyPOI_4_DetailPage.cs

Abstract:

    Populate the original nearby point of interest page and connect its
    command bar, contact, map and feedback controls.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.ApplicationModel.DataTransfer;
using Windows.Devices.Geolocation;
using Windows.UI.StartScreen;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;
using YellowPageUAP.DataSource;
using YellowPageUAP.Location;

namespace YellowPageUAP.Views;

public sealed partial class NearbyPOI_4_DetailPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();

    private HY114BasicInfo _basicInfo = null!;
    private HY114NearbyPOI _poi = null!;
    private string _tileId = null!;


    public NearbyPOI_4_DetailPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    //
    // Keep an absent response provider distinct from a negative status
    // returned by the original service.
    //

    internal Func<string, IReadOnlyDictionary<string, string?>, Task<string?>>? LoadCustomerDetail { get; set; }
    internal Func<Task<BasicGeoposition>>? GetShiftedPosition { get; set; }
    internal Func<string?, string?, Task>? RequestCall { get; set; }

    private async void navigationHelper_LoadState(object sender, LoadStateEventArgs e)
    {
        if (e.NavigationParameter is HY114BasicInfo info)
        {
            _basicInfo = info;
            _tileId = string.Format(CultureInfo.CurrentCulture, "NearbyPoi-{0}", info.ID);

            await LoadData();
            RefreshPinOrUnpinBtns();
        }
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs e)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs e)
    {
        DataTransferManager.GetForCurrentView().DataRequested += OnShareDataRequested;
        navigationHelper.OnNavigatedTo(e);
        ((App)Application.Current).NavigatedToPage(GetType(), e.NavigationMode.ToString());
    }

    protected override void OnNavigatedFrom(NavigationEventArgs e)
    {
        DataTransferManager.GetForCurrentView().DataRequested -= OnShareDataRequested;
        navigationHelper.OnNavigatedFrom(e);
    }

    private void OnShareDataRequested(DataTransferManager sender, DataRequestedEventArgs args)
    {
        args.Request.Data.Properties.Title = _basicInfo.Name!;
        args.Request.Data.Properties.Description = _basicInfo.Address!;
        args.Request.Data.SetText(string.Format(
            CultureInfo.CurrentCulture,
            "{0}\r\n{1}\r\n{2}",
            _basicInfo.Name,
            _basicInfo.Tel,
            _basicInfo.Address
        ));
    }

    private async Task LoadData()
    {
        if (LoadCustomerDetail is not { } load)
        {
            return;
        }

        HelpFunctions.ShowProgressBar(pb);

        var ds = new HY114CustDetailsDS { GetResponse = load };

        if (await ds.LoadRemoteData(_basicInfo.ID))
        {
            //
            // The navigation record supplies the category glyph. The
            // service record supplies the text and the point on the map.
            //

            _poi = ds.POI!;
            _poi.BasicInfo.GlyphValue = _basicInfo.GlyphValue;
            DefaultViewModel["POI"] = _poi;

            map.SetCenter(_poi.GeoInfo.Latitude, _poi.GeoInfo.Longitude);
            map.ShowMyLocation(LocationHelper.Latitude, LocationHelper.Longitude);
            map.PointName = _poi.BasicInfo.Name!;

            lv_Header.Visibility = Visibility.Collapsed;
            sv_Content.Visibility = Visibility.Visible;

            var point = new BasicGeoposition
            {
                Latitude = _poi.GeoInfo.Latitude,
                Longitude = _poi.GeoInfo.Longitude
            };

            if (GetShiftedPosition is { } getPosition)
            {
                BasicGeoposition position = await getPosition();
                custom_address.Distance = Utils.CalculateDistance(position, point);
            }
        }
        else
        {
            lv_Header.Visibility = Visibility.Visible;
            sv_Content.Visibility = Visibility.Collapsed;
        }

        HelpFunctions.HideProgressBar(pb);
    }

    private void HyperlinkButton_Click(object sender, RoutedEventArgs e)
    {
        Frame.Navigate(typeof(FeedbackPage), _poi.BasicInfo);
    }

    private async void CallHotlineControl_OnButtonClick()
    {
        if (RequestCall is { } call)
        {
            await call(_poi.BasicInfo.Tel, _poi.BasicInfo.Name);
        }
    }

    private void btn_Share_Click(object sender, RoutedEventArgs e)
    {
        DataTransferManager.ShowShareUI();
    }

    private async void btn_PinToStart_Click(object sender, RoutedEventArgs e)
    {
        await PinHelper.PinToStart(
            _tileId,
            PoiDetailPageType.NearByPoi,
            _basicInfo.Name,
            _basicInfo.Tel,
            _basicInfo.ToUriParameterStr(),
            heroControl.LogoUIElement
        );

        RefreshPinOrUnpinBtns();
    }

    private async void btn_UnPinToStart_Click(object sender, RoutedEventArgs e)
    {
        await PinHelper.DeleteTileIfExist(_tileId);
        RefreshPinOrUnpinBtns();
    }

    private void RefreshPinOrUnpinBtns()
    {
        bool exists = SecondaryTile.Exists(_tileId);
        appBtn_pin.Visibility = exists ? Visibility.Collapsed : Visibility.Visible;
        appBtn_unPin.Visibility = exists ? Visibility.Visible : Visibility.Collapsed;
    }

}
