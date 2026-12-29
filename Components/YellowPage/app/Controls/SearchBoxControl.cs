/*++

Module Name:

    SearchBoxControl.cs

Abstract:

    Load the Nearby Numbers search popup from its original XAML. Bind
    the two storyboards, search history and result page navigation.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.ObjectModel;
using Windows.Foundation;
using Windows.UI;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Controls.Primitives;
using Windows.UI.Xaml.Markup;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Media.Animation;
using YellowPageUAP.Views;

namespace YellowPageUAP.Controls;

public sealed partial class SearchBoxControl : UserControl
{
    private ObservableCollection<string> searchHistoryItems = new();


    public SearchBoxControl()
    {
        InitializeComponent();
        asbSearch.ItemsSource = searchHistoryItems;
        InitializeSearchPanel();
    }


    private void InitializeSearchPanel()
    {
        grdOverlay.Width = Window.Current.Bounds.Width;
        grdOverlay.Height = Window.Current.Bounds.Height;
        pppSearchPanel.Opened += PppSearchPanel_Opened;
    }

    private void PppSearchPanel_Opened(object? sender, object e)
    {
        asbSearch.Focus(FocusState.Programmatic);
    }

    private void SubmitSearch(string? keyword)
    {
        if (string.IsNullOrEmpty(keyword))
        {
            return;
        }

        HideSearchBox();

        var frame = Window.Current.Content as Frame;
        frame!.Navigate(typeof(SearchResultPage), keyword);
    }

    private void ShowSearchBox()
    {
        //
        // The popup is rooted at the window. Measure the content in that
        // coordinate space before opening it and running the original XAML.
        //

        GeneralTransform transform = Content.TransformToVisual(Window.Current.Content);
        Point origin = transform.TransformPoint(new Point(0, 0));

        pppSearchPanel.HorizontalOffset = -origin.X;
        pppSearchPanel.VerticalOffset = -origin.Y;
        asbSearch.Margin = new Thickness(12, origin.Y + 8, 12, 0);
        pppSearchPanel.IsOpen = true;

        sbCollapseSearch.Stop();
        double width = Math.Truncate(Window.Current.Bounds.Width - 24);

        asbSearch.Visibility = Visibility.Visible;
        grdOverlay.Background = new SolidColorBrush(Colors.Black);
        grdOverlay.Opacity = 0.35;
        asbSearch.Opacity = 1;
        sbExpandSearchKeyFrame.Value = width;
        sbExpandSearch.Begin();
    }

    private void HideSearchBox()
    {
        pppSearchPanel.IsOpen = false;
        sbExpandSearch.Stop();
        sbCollapseSearchKeyFrame.Value = Math.Truncate(Window.Current.Bounds.Width - 24);
        sbCollapseSearch.Begin();

        asbSearch.Text = string.Empty;
        asbSearch.IsSuggestionListOpen = false;
        searchHistoryItems.Clear();
        asbSearch.Visibility = Visibility.Collapsed;
        grdOverlay.Background = null;
        grdOverlay.Opacity = 0;
    }

    private void UpdateHistory(string keyword)
    {
        var history = ((App)Application.Current).SearchHistory.GetSuggestions(keyword);

        searchHistoryItems.Clear();
        foreach (string item in history)
        {
            searchHistoryItems.Add(item);
        }
    }

    private void asbSearch_TextChanged(AutoSuggestBox sender, AutoSuggestBoxTextChangedEventArgs args)
    {
        if (args.Reason == AutoSuggestionBoxTextChangeReason.UserInput)
        {
            UpdateHistory(sender.Text);
        }
    }

    private void asbSearch_GotFocus(object sender, RoutedEventArgs e) => ShowSearchBox();

    private void asbSearch_LostFocus(object sender, RoutedEventArgs e) => HideSearchBox();

    private void SearchButton_Click(object sender, RoutedEventArgs e) => SubmitSearch(asbSearch.Text);

    private void asbSearch_QuerySubmitted(AutoSuggestBox sender, AutoSuggestBoxQuerySubmittedEventArgs args)
    {
        string? input = args.ChosenSuggestion as string;
        if (string.IsNullOrEmpty(input))
        {
            input = args.QueryText;
        }

        SubmitSearch(input);
    }

    private void btnSearch_Click(object sender, RoutedEventArgs e) => ShowSearchBox();
}
