/*++

Module Name:

    MainPage.cs

Abstract:

    Load the Nearby Numbers main page from its packaged XAML. Bind the
    fields and event targets used by the original component connector.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.Graphics.Display;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Data;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Activation;
using YellowPageUAP.Controls;
using YellowPageUAP.Views;

namespace YellowPageUAP;

public sealed partial class MainPage : Page
{
    private readonly MainPageNavigation _navigation;
    private bool _isInitialized;
    private bool _isHeaderMinimized;


    public MainPage()
    {
        _navigation = new MainPageNavigation(this);
        InitializeComponent();

        NavigationCacheMode = NavigationCacheMode.Required;
        InitializeGridResources();
        ResetHeader();
        PopulateHeader();
        SizeCityName();
        ArrangeHeaderBackgroundCharacters();
    }

    //
    // The original override completes without awaiting the tile dispatcher.
    // Keep its async void exception delivery to the UI synchronization context.
    //

#pragma warning disable CS1998
    protected override async void OnNavigatedTo(NavigationEventArgs e)
    {
        ((App)Application.Current).NavigatedToPage(typeof(MainPage), e.NavigationMode.ToString());
        _navigation.OnNavigatedTo(e);

        ResetHeader();
        PopulateHeader();
        SizeCityName();
        ArrangeHeaderBackgroundCharacters();
    }
#pragma warning restore CS1998

    private void Page_Loaded(object sender, RoutedEventArgs e)
    {
        if (!_isInitialized)
        {
            _isInitialized = true;
            DisplayInformation.GetForCurrentView().OrientationChanged += OnOrientationChanged;
            ResetHeader();
            PostInitialize();
        }

        _navigation.OnLoaded();
    }

    private void txtCityNameLarge_Tapped(object sender, TappedRoutedEventArgs e)
    {
        MainPageNavigation.OnCityNameTapped();
    }

    private void ScrollViewer_ViewChanged(object? sender, ScrollViewerViewChangedEventArgs e)
    {
        const double range = headerMaxHeight - headerMinHeight;
        double offset = (sender as ScrollViewer)!.VerticalOffset;

        if (offset >= range)
        {
            grdHeader.Height = headerMinHeight;
            txtCityNameSmall.Opacity = 1.0;
            _isHeaderMinimized = true;
        }
        else if (offset < 0.0)
        {
            offset = 0.0;
        }

        //
        // The header can only shrink during this visit. Returning the
        // viewer to the top does not expand it until ResetHeader runs.
        //

        if (!_isHeaderMinimized && offset <= range)
        {
            grdHeader.Height = Math.Min(headerMaxHeight - offset, grdHeader.Height);
            txtCityNameSmall.Opacity = (headerMaxHeight - grdHeader.Height) / range;
        }
    }

    private void btnLocation_Click(object sender, RoutedEventArgs e)
    {
        ResetHeader();
        Frame.Navigate(typeof(LocationSelectorPage));
    }

}
