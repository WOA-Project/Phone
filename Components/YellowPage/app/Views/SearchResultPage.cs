/*++

Module Name:

    SearchResultPage.cs

Abstract:

    Load the packaged search results page and connect its query box,
    result template and progress indicator to their original handlers.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.ObjectModel;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.UI.ViewManagement;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Navigation;
using YellowPageUAP.Activation;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;
using YellowPageUAP.DataSource;

namespace YellowPageUAP.Views;

public sealed partial class SearchResultPage : Page
{
    private NavigationHelper navigationHelper;
    private SearchResultNavigation _search = null!;
    private HY114T9SearchDS? dsT9;
    private HY114InfoListDS? dsPOI;
    private ObservableCollection<string> suggestions = new();


    public SearchResultPage()
    {
        InitializeComponent();

        navigationHelper = new NavigationHelper(this);
        navigationHelper.LoadState += NavigationHelper_LoadState;

        // The navigation helper is made once the page and its named elements are loaded.
        var app = (App)Application.Current;
        _search = new SearchResultNavigation(
            this,
            asb_Query,
            args => navigationHelper.OnNavigatedTo(args),
            app.NavigatedToPage,
            app.SearchHistory,
            BindResults,
            deferBinding: true,
            suggestions: suggestions
        );
        _search.BindSuggestions();
        NavigationCacheMode = NavigationCacheMode.Required;
    }

    public NavigationHelper NavigationHelper => navigationHelper;

    //
    // The host supplies service responses and the phone action.
    //

    internal event Action<string, bool>? SearchRequested;
    internal event Action<string?, string?>? CallRequested;
    internal Func<string?, string?, Task>? RequestCall { get; set; }


    protected override void OnNavigatedTo(NavigationEventArgs e)
    {
        _search.OnNavigatedTo(e);
    }

    protected override void OnNavigatedFrom(NavigationEventArgs e)
    {
        navigationHelper.OnNavigatedFrom(e);
    }

    private void NavigationHelper_LoadState(object sender, LoadStateEventArgs e)
    {
        _search.OnLoadState(e.NavigationParameter, e.PageState);
    }

    private void SearchBoxControl_OnSearchTapped(string keyword)
    {
        _search.Search(keyword);
    }

    public void ShowSuggestions()
    {
        _search.UpdateHistoryItems(asb_Query.Text);
    }

    private void BindResults(string input, bool t9)
    {
        var app = (App)Application.Current;

        if (app.GetListResponse is not { } request)
        {
            SearchRequested?.Invoke(input, t9);
            return;
        }

        //
        // The page keeps the last source for each type of search.
        // Each query starts with a new source and sort order 1.
        //

        HY114BaseDS source;

        if (t9)
        {
            dsT9 = new HY114T9SearchDS(input, 1, false);
            source = dsT9;
        }
        else
        {
            dsPOI = new HY114InfoListDS(input, 1, false);
            source = dsPOI;
        }

        source.RequestList = request;
        source.GetShiftedPosition = app.GetShiftedPosition;
        source.OnDataLoading += Ds_OnDataLoading;
        source.OnDataLoaded += Ds_OnDataLoaded;

        lv.ItemsSource = source;

        //
        // The ItemsSource setter can synchronously start another query.
        // Read the current source for this branch after the list binds.
        //

        DataContext = t9 ? dsT9! : dsPOI!;
    }

    private void Ds_OnDataLoading()
    {
        HelpFunctions.ShowProgressBar(pb);
    }

    private void Ds_OnDataLoaded()
    {
        HelpFunctions.HideProgressBar(pb);
        lv.Focus(FocusState.Pointer);
        InputPane.GetForCurrentView().TryHide();
    }

    private async void SearchResult_OnCallTapped(object sender)
    {
        var item = sender as ListItemControl;

        if (item!.DataContext is not HY114NearbyPOI result)
        {
            return;
        }

        string? number = result.BasicInfo.Tel;
        string? name = result.BasicInfo.Name;

        if (RequestCall is { } call)
        {
            await call(number, name);
        }
        else
        {
            CallRequested?.Invoke(number, name);
        }
    }

    private void SearchResult_OnDetailTapped(object sender)
    {
        var item = sender as ListItemControl;

        if (item!.DataContext is not HY114NearbyPOI result)
        {
            return;
        }

        Type destination;

        switch (result.BasicInfo.Type)
        {
            case "0":
                destination = typeof(HotLine_4_DetailPage);
                break;

            case "1":
                destination = typeof(NearbyPOI_4_DetailPage);
                break;

            default:
                return;
        }

        Frame.Navigate(destination, result.BasicInfo);
    }
}
