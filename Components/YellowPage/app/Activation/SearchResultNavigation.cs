/*++

Module Name:

    SearchResultNavigation.cs

Abstract:

    Handle navigation and page state for YellowPageUAP.Views.SearchResultPage.
    The page supplies its asb_Query control and the search request callback.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.ObjectModel;
using Windows.UI.ViewManagement;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;

namespace YellowPageUAP.Activation;

internal sealed class SearchResultNavigation
{
    private readonly Page _page;
    private readonly AutoSuggestBox _query;
    private readonly Action<NavigationEventArgs> _navigationHelper;
    private readonly Action<Type, string> _navigatedToPage;
    private readonly SearchHistoryService _history;
    private readonly ObservableCollection<string> _suggestions;
    private readonly Action<string, bool> _startSearch;

    internal SearchResultNavigation(
        Page page,
        AutoSuggestBox query,
        Action<NavigationEventArgs> navigationHelper,
        Action<Type, string> navigatedToPage,
        SearchHistoryService history,
        Action<string, bool> startSearch,
        bool deferBinding = false,
        ObservableCollection<string>? suggestions = null
    )
    {
        _page = page;
        _query = query;
        _navigationHelper = navigationHelper;
        _navigatedToPage = navigatedToPage;
        _history = history;
        _suggestions = suggestions ?? new ObservableCollection<string>();
        _startSearch = startSearch;

        //
        // Connection 2 on SearchResultPage supplies asb_Query.
        //

        _query.TextChanged += OnTextChanged;
        _query.QuerySubmitted += OnQuerySubmitted;

        if (!deferBinding)
        {
            BindSuggestions();
        }
    }

    internal void BindSuggestions()
    {
        _query.ItemsSource = _suggestions;
    }

    internal void OnNavigatedTo(NavigationEventArgs args)
    {
        _navigationHelper(args);
        _navigatedToPage(_page.GetType(), args.NavigationMode.ToString());

        //
        // The helper can already have raised LoadState for this URI.
        // The page checks it again after reporting the navigation.
        //

        if (args.NavigationMode == NavigationMode.New && args.Parameter is Uri uri)
        {
            Search(Protocol.GetInput(uri));
        }
    }

    internal void OnLoadState(object? parameter, object? pageState)
    {
        if (pageState != null)
        {
            return;
        }

        if (parameter is string text)
        {
            Search(text);
        }
        else if (parameter is Uri uri)
        {
            Search(Protocol.GetInput(uri));
        }
    }

    private void OnTextChanged(AutoSuggestBox sender, AutoSuggestBoxTextChangedEventArgs args)
    {
        if (args.Reason != AutoSuggestionBoxTextChangeReason.UserInput)
        {
            return;
        }

        //
        // Clearing the collection notifies XAML synchronously. Capture
        // the input before a listener can change the query box.
        //

        UpdateHistoryItems(sender.Text);
    }

    internal void UpdateHistoryItems(string keyword)
    {
        _suggestions.Clear();

        foreach (string suggestion in _history.GetSuggestions(keyword))
        {
            _suggestions.Add(suggestion);
        }
    }

    private void OnQuerySubmitted(AutoSuggestBox sender, AutoSuggestBoxQuerySubmittedEventArgs args)
    {
        Search(args.QueryText);
    }

    internal void Search(string? input)
    {
        if (string.IsNullOrEmpty(input))
        {
            return;
        }

        _query.Text = input;
        InputPane.GetForCurrentView().TryHide();
        _startSearch(input, Protocol.IsT9(input));
        _history.RecordSearch(input);
    }
}
