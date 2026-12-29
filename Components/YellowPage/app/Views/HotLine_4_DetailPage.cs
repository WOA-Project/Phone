/*++

Module Name:

    HotLine_4_DetailPage.cs

Abstract:

    Bind the original hotline brand detail page. Use the selected
    listing for feedback, sharing and tiles, and the returned brand
    record for the call button.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.ApplicationModel.DataTransfer;
using Windows.UI.StartScreen;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;
using YellowPageUAP.DataSource;

namespace YellowPageUAP.Views;

public sealed partial class HotLine_4_DetailPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();

    private HY114BasicInfo _basicInfo = null!;
    private HY114HotLineBrand _brand = null!;
    private string _tileId = null!;


    public HotLine_4_DetailPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    //
    // The host supplies the response body and the phone action.
    //

    internal Func<string, IReadOnlyDictionary<string, string?>, Task<string?>>? LoadGroupDetail { get; set; }
    internal Func<string?, string?, Task>? RequestCall { get; set; }

    private async void navigationHelper_LoadState(object sender, LoadStateEventArgs e)
    {
        if (e.NavigationParameter is HY114BasicInfo info)
        {
            _basicInfo = info;
            _tileId = string.Format("Hotline-{0}", _basicInfo.ID);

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
            "{0}\r\n{1}\r\n{2}",
            _basicInfo.Name,
            _basicInfo.Tel,
            _basicInfo.Address
        ));
    }

    private async Task LoadData()
    {
        if (LoadGroupDetail is not { } load)
        {
            return;
        }

        HelpFunctions.ShowProgressBar(pb);
        var ds = new HY114GroupDetailDS { GetResponse = load };

        if (await ds.LoadRemoteData(_basicInfo.ID))
        {
            ds.Brand!.BasicInfo.GlyphValue = _basicInfo.GlyphValue;
            defaultViewModel["Brand"] = ds.Brand;
            _brand = ds.Brand;

            lv_Header.Visibility = Visibility.Collapsed;
            sv_Content.Visibility = Visibility.Visible;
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
        Frame.Navigate(typeof(FeedbackPage), _basicInfo);
    }

    private async void CallHotlineControl_OnButtonClick()
    {
        if (RequestCall is { } call)
        {
            await call(_brand.BasicInfo.Tel, _brand.BasicInfo.Name);
        }
    }

    private void btn_AllNumbers_Click(object sender, RoutedEventArgs e)
    {
        Frame.Navigate(typeof(HotLine_5_ListPage), _basicInfo);
    }

    private void btn_Share_Click(object sender, RoutedEventArgs e)
    {
        DataTransferManager.ShowShareUI();
    }

    private async void btn_PinToStart_Click(object sender, RoutedEventArgs e)
    {
        await PinHelper.PinToStart(
            _tileId,
            PoiDetailPageType.HotLine,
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
