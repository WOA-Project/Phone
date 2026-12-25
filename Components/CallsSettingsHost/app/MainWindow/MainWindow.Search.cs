/*++

Module Name:

    MainWindow.Search.cs

Abstract:

    The search box, its suggestions and where it is.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace CallsSettingsApp;

public sealed partial class MainWindow
{
    private const int Suggestions = 5;

    private AutoSuggestBox MakeSearchBox()
    {
        var box = new AutoSuggestBox
        {
            PlaceholderText = Texts.Find("SettingsSearchBox_TextBox/PlaceholderText"),
            QueryIcon = new SymbolIcon(Symbol.Find),
            MaxWidth = 336,
            HorizontalAlignment = HorizontalAlignment.Stretch,
            UpdateTextOnSelect = false,
            ItemTemplate = (DataTemplate)Application.Current.Resources["SearchSuggestion"],
        };
        AutomationProperties.SetName(
            box,
            Texts.Find(
                "SettingsSearchBox_TextBox/[using:Windows.UI.Xaml.Automation]AutomationProperties/Name"
            ) ?? ""
        );
        AutomationProperties.SetAutomationId(box, "SettingsSearchBox");
        box.TextChanged += (_, e) =>
        {
            if (e.Reason == AutoSuggestionBoxTextChangeReason.SuggestionChosen)
            {
                return;
            }
            if (box.Text.Trim().Length == 0)
            {
                box.ItemsSource = null;
                return;
            }
            List<SearchResult> found = Search.Find(box.Text);
            var shown = found
                .Take(Suggestions)
                .Select(result => new Suggestion(result.Glyph, result.Text, result))
                .ToList();
            if (found.Count > Suggestions)
            {
                shown.Add(
                    new Suggestion("", Texts.Find("ShowMoreResultsTextBlock/Text") ?? "", null)
                );
            }
            if (found.Count == 0)
            {
                shown.Add(new Suggestion("", SearchView.NoResults(box.Text), null));
            }
            box.ItemsSource = shown;
        };
        box.QuerySubmitted += (_, e) =>
        {
            string query = box.Text.Trim();
            if (query.Length == 0)
            {
                return;
            }
            SearchResult? result = (e.ChosenSuggestion as Suggestion)?.Result;
            foreach (AutoSuggestBox other in searchBoxes)
            {
                other.Text = "";
            }
            if (searchOpen)
            {
                searchOpen = false;
                Arrange();
            }
            if (result == null)
            {
                ShowResults(query);
            }
            else
            {
                Reset();
                OpenResult(result);
            }
        };
        searchBoxes.Add(box);
        return box;
    }

    /// <summary>The search box as it is in the title bar: round, with the magnifier on the left.</summary>
    private void PlaceSearch()
    {
        paneSearch!.MaxWidth = double.PositiveInfinity;
        paneSearch.QueryIcon = null;
        paneSearch.Style = Appearance.Style("TitleSearch");
        var icon = new FontIcon
        {
            Glyph = "\uE721",
            FontSize = 14,
            Style = Appearance.Style("IconText"),
            IsHitTestVisible = false,
            HorizontalAlignment = HorizontalAlignment.Left,
            Margin = new Thickness(13, 0, 0, 0),
        };
        AutomationProperties.SetAccessibilityView(
            icon,
            Microsoft.UI.Xaml.Automation.Peers.AccessibilityView.Raw
        );
        SearchPlace.Children.Add(paneSearch);
        SearchPlace.Children.Add(icon);
        AutomationProperties.SetName(SearchButton, AutomationProperties.GetName(paneSearch));
        AutomationProperties.SetAutomationId(SearchButton, "SearchButton");
        paneSearch.LostFocus += (_, _) =>
            DispatcherQueue.TryEnqueue(() =>
            {
                if (searchOpen && FocusManager.GetFocusedElement(Root.XamlRoot) is not TextBox)
                {
                    searchOpen = false;
                    Arrange();
                }
            });
    }

    /// <summary>In a narrow window, the button for the search has been used.</summary>
    private bool searchOpen;

    private void PlaceSearchFor(bool narrow)
    {
        double width = Root.ActualWidth;
        SearchPlace.Visibility = narrow && !searchOpen ? Visibility.Collapsed : Visibility.Visible;
        SearchPlace.Width = Math.Max(
            80,
            Math.Min(
                SearchWidth,
                narrow ? width - 96 - CaptionWidth + 40 : width - 2 * CaptionWidth
            )
        );
        SearchPlace.HorizontalAlignment = narrow
            ? HorizontalAlignment.Left
            : HorizontalAlignment.Center;
        SearchPlace.Margin = new Thickness(narrow ? 96 : 0, 8, 0, 0);
        SearchButton.Visibility = narrow && !searchOpen ? Visibility.Visible : Visibility.Collapsed;
        bool title = !narrow || width >= 500 && !searchOpen;
        WindowTitle.Visibility = title ? Visibility.Visible : Visibility.Collapsed;
        SearchButton.Margin = new Thickness(title ? 150 : 96, 8, 0, 0);
        KeepClickable();
    }

    private void ShowResults(string query)
    {
        if (Top is not SearchView view)
        {
            Reset();
            view = new SearchView(OpenResult, Appearance.IsWindows11 ? null : MakeSearchBox());
            view.Show(query);
            Push(view);
        }
        else
        {
            view.Show(query);
        }
    }

    private void FocusSearch()
    {
        if (Appearance.IsWindows11 && IsNarrow)
        {
            searchOpen = true;
            Navigation.IsPaneOpen = false;
            Arrange();
            SearchPlace.UpdateLayout();
        }
        searchBoxes
            .LastOrDefault(box => box != paneSearch && box.IsLoaded)
            ?.Focus(FocusState.Keyboard);
        if (Appearance.IsWindows11 || Navigation.IsPaneVisible)
        {
            paneSearch?.Focus(FocusState.Keyboard);
        }
    }
}
