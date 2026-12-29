/*++

Module Name:

    SearchView.cs

Abstract:

    The results of a search.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

/// <summary>The results of a search on a page of their own.</summary>
internal sealed class SearchView : View
{
    private readonly SettingColumn content = new() { Padding = new Thickness(0, 0, 0, 24) };
    private readonly StackPanel list = new();
    private readonly TextBlock status = new() { TextWrapping = TextWrapping.Wrap };
    private readonly Action<SearchResult> open;

    public SearchView(Action<SearchResult> open, AutoSuggestBox? search)
        : base(Texts.Find("SettingsSearchResults_PageTitle/Text") ?? "")
    {
        this.open = open;
        AutomationProperties.SetLiveSetting(
            status,
            Microsoft.UI.Xaml.Automation.Peers.AutomationLiveSetting.Polite
        );
        if (search != null)
        {
            search.Margin = new Thickness(0, 0, 0, 20);
            SettingColumn.SetWide(search, search.MaxWidth);
            content.Children.Add(search);
        }
        content.Children.Add(status);
        content.Children.Add(list);
    }

    public string Query { get; private set; } = "";
    public override UIElement Content => content;

    public void Show(string query)
    {
        Query = query;
        list.Children.Clear();
        List<SearchResult> results = Search.Find(query);
        foreach (SearchResult result in results)
        {
            list.Children.Add(Row(result.Glyph, result.Text, null, () => open(result)));
        }
        status.Text = results.Count == 0 ? NoResults(query) : "";
        status.Visibility = results.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    public static string NoResults(string query) =>
        (Texts.Find("SettingsSearchResultsList_NoResultsText") ?? "").Replace("%1!s!", query);
}
