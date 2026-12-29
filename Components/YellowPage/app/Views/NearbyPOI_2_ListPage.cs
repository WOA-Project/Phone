/*++

Module Name:

    NearbyPOI_2_ListPage.cs

Abstract:

    Bind the selected category group to the second-level YellowPage list.
    Dispatch the selected item to the original category or service page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;
using YellowPageUAP.Location;

namespace YellowPageUAP.Views;

public sealed partial class NearbyPOI_2_ListPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();
    private CategoryGroup _categoryGroup = null!;


    public NearbyPOI_2_ListPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;

        NavigationCacheMode = NavigationCacheMode.Required;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    private void navigationHelper_LoadState(object sender, LoadStateEventArgs e)
    {
        if (e.PageState == null && e.NavigationParameter is CategoryGroup group)
        {
            _categoryGroup = group;
            LoadData();
        }
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs e)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs e)
    {
        navigationHelper.OnNavigatedTo(e);
        ((App)Application.Current).NavigatedToPage(GetType(), e.NavigationMode.ToString());
    }

    protected override void OnNavigatedFrom(NavigationEventArgs e)
    {
        navigationHelper.OnNavigatedFrom(e);
    }

    private void LoadData()
    {
        DefaultViewModel["Name"] = _categoryGroup.GlyphText;
        DefaultViewModel["Result"] = _categoryGroup.Categories;
    }

    private void lv_ItemClick(object sender, ItemClickEventArgs e)
    {
        var category = e.ClickedItem as HY114Category;
        var rootFrame = Window.Current.Content as Frame;

        switch (category!.Type)
        {
            case CategoryTypes.CT_QuickService:
                QuickServiceClick(category, rootFrame!);
                break;

            case CategoryTypes.CT_HotLine:
                rootFrame!.Navigate(typeof(HotLine_3_ListPage), category);
                break;

            case CategoryTypes.CT_NearbyPOI:
                rootFrame!.Navigate(typeof(NearbyPOI_3_ListPage), category);
                break;
        }
    }

    private void QuickServiceClick(HY114Category c, Frame rootFrame)
    {
        if (c.Type2 == CategoryTypes.CT_QuickService_Page)
        {
            rootFrame.Navigate(Type.GetType(c.Page)!, c);
            return;
        }

        if (c.Type2 != CategoryTypes.CT_QuickServce_Url)
        {
            return;
        }

        //
        // Only these service codes use composite formatting. All other
        // addresses pass through as supplied by the category record.
        //

        string url;

        switch (c.Code)
        {
            case "Q52001":
                url = string.Format(CultureInfo.CurrentCulture, c.Url, Settings.Current.PhoneNumber);
                break;

            case "Q51001":
                url = string.Format(
                    CultureInfo.CurrentCulture,
                    c.Url,
                    LocationHelper.Latitude,
                    LocationHelper.Longitude,
                    Settings.Current.PhoneNumber
                );
                break;

            case "Q52003":
            case "Q52004":
            case "Q54001":
            case "Q54002":
            case "Q54003":
            case "Q54004":
                url = string.Format(
                    CultureInfo.CurrentCulture,
                    c.Url,
                    LocationHelper.Latitude,
                    LocationHelper.Longitude
                );
                break;

            default:
                url = c.Url;
                break;
        }

        rootFrame.Navigate(typeof(WebViewPage), url);
    }

}
