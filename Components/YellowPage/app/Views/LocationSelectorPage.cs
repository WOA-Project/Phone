/*++

Module Name:

    LocationSelectorPage.cs

Abstract:

    Load the packaged Nearby Numbers city selector. Bind the original
    zoom views, confirm a change of city and return to the caller.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using CommonLibrary;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Data;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.Location;

namespace YellowPageUAP.Views;

public sealed partial class LocationSelectorPage : Page
{
    private readonly NavigationHelper navigationHelper;
    private readonly ObservableDictionary defaultViewModel = new();
    private readonly LocalAdminDS ds = LocalAdminDS.GetInstance();


    public LocationSelectorPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += navigationHelper_LoadState;
        navigationHelper.SaveState += navigationHelper_SaveState;
    }

    public ObservableDictionary DefaultViewModel => defaultViewModel;

    public NavigationHelper NavigationHelper => navigationHelper;

    private async void navigationHelper_LoadState(object sender, LoadStateEventArgs args)
    {
        await LoadData();
    }

    private void navigationHelper_SaveState(object sender, SaveStateEventArgs args)
    {
    }

    protected override void OnNavigatedTo(NavigationEventArgs args)
    {
        ((App)Application.Current).NavigatedToPage(GetType(), args.NavigationMode.ToString());
        navigationHelper.OnNavigatedTo(args);
    }

    protected override void OnNavigatedFrom(NavigationEventArgs args)
    {
        navigationHelper.OnNavigatedFrom(args);
    }

    private async void lv_Pinyin_ItemClick(object sender, ItemClickEventArgs args)
    {
        var city = (args.ClickedItem as AdminCity)!;

        //
        // The confirmation compares the code with the cached city.
        // Choosing the same code still applies the administrative
        // settings and returns through the navigation helper.
        //

        if (city.CityCode != LocationHelper.AdminCode)
        {
            string text = string.Format(
                HelpFunctions.LoadResourceString("YPlocation_change"),
                city.CityName
            );

            int command = await HelpFunctions.ShowDialogAsync(
                text,
                HelpFunctions.LoadResourceString("YPcommand_ok"),
                HelpFunctions.LoadResourceString("YPcommand_cancel")
            );

            if (command != 0)
            {
                return;
            }
        }

        LocationHelper.ChangeAdminSetting(city.CityName, city.CityCode);
        navigationHelper.GoBack();
    }

    private void SemanticZoom_ViewChangeStarted(object? sender, SemanticZoomViewChangedEventArgs args)
    {
        lv_Pinyin.Visibility = args.IsSourceZoomedInView ? Visibility.Collapsed : Visibility.Visible;
        BottomAppBar.Visibility = lv_Pinyin.Visibility;
    }

}
