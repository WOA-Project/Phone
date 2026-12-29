/*++

Module Name:

    HotLine_5_ListPage.cs

Abstract:

    Load the original hotline branch list and connect the title, loading
    indicator and result rows to the selected group.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Threading.Tasks;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;
using YellowPageUAP.DataSource;

namespace YellowPageUAP.Views;

public sealed partial class HotLine_5_ListPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();
    private HY114BasicInfo _basicInfo = null!;
    private HY114GroupCustListDS ds = null!;


    public HotLine_5_ListPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;

        NavigationCacheMode = NavigationCacheMode.Required;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    internal Func<string?, string?, Task>? RequestCall { get; set; }

    private void navigationHelper_LoadState(object sender, LoadStateEventArgs args)
    {
        if (args.PageState == null && args.NavigationParameter is HY114BasicInfo info)
        {
            _basicInfo = info;
            LoadData();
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

    private void LoadData()
    {
        ctrl_Title.TitleText = _basicInfo.Name!;

        var app = (App)Application.Current;
        if (app.GetListResponse is not { } request)
        {
            return;
        }

        ds = new HY114GroupCustListDS(_basicInfo.GroupID, 1, false)
        {
            RequestList = request,
            GetShiftedPosition = app.GetShiftedPosition
        };

        ds.OnDataLoading += Ds_OnDataLoading;
        ds.OnDataLoaded += Ds_OnDataLoaded;

        lv.ItemsSource = ds;
        DataContext = ds;
    }

    private void Ds_OnDataLoading()
    {
        ctrl_Title.ShowProgressRing(true);
    }

    private void Ds_OnDataLoaded()
    {
        ctrl_Title.ShowProgressRing(false);
    }

    private async void Control_OnCallTapped(object sender)
    {
        if (((ListItemControl)sender).DataContext is HY114NearbyPOI result &&
            RequestCall is { } call)
        {
            await call(result.BasicInfo.Tel, result.BasicInfo.Name);
        }
    }

    private void Control_OnDetailTapped(object sender)
    {
        if (((ListItemControl)sender).DataContext is HY114NearbyPOI result)
        {
            Frame.Navigate(typeof(HotLine_6_DetailPage), result.BasicInfo);
        }
    }

}
