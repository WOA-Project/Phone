/*++

Module Name:

    HomeView.cs

Abstract:

    The home page with a tile for each category.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

/// <summary>The categories. The original describes them by pages that aren't here, so the names of the pages that are here do it.</summary>
internal sealed class HomeView : View
{
    private readonly StackPanel content = new() { Padding = new Thickness(0, 0, 0, 24) };

    public HomeView(Action<Category> open, AutoSuggestBox? search)
        : base(Texts.Find("HomeLabel/Text") ?? "")
    {
        if (search != null)
        {
            var title = new TextBlock
            {
                Text = Texts.Find("SettingsAppTitle/Text"),
                Style = Appearance.Style("PageTitle"),
                HorizontalAlignment = HorizontalAlignment.Center,
                TextAlignment = TextAlignment.Center,
                Margin = new Thickness(0, 11, 0, 15),
            };
            AutomationProperties.SetHeadingLevel(
                title,
                Microsoft.UI.Xaml.Automation.Peers.AutomationHeadingLevel.Level1
            );
            search.Margin = new Thickness(0, 20, 0, 32);
            content.Children.Add(title);
            content.Children.Add(search);
        }
        var tiles = PageCatalog
            .Navigation.Select(category =>
                Row(
                    category.Glyph,
                    category.Title,
                    string.Join(
                        ", ",
                        category.Pages.Select(page => Texts.Find(PageCatalog.Get(page.Name).Title!))
                    ),
                    () => open(category)
                )
            )
            .ToList();
        if (Appearance.IsWindows11)
        {
            foreach (Button tile in tiles)
            {
                content.Children.Add(tile);
            }
            return;
        }
        // Tiles beside each other, below each other when there is no room.
        content.Children.Add(
            new ItemsRepeater
            {
                ItemsSource = tiles,
                Layout = new UniformGridLayout
                {
                    MinItemWidth = 250,
                    MinItemHeight = 84,
                    MinColumnSpacing = 8,
                    MinRowSpacing = 8,
                    ItemsStretch = UniformGridLayoutItemsStretch.Fill,
                    MaximumRowsOrColumns = 4,
                },
            }
        );
    }

    public override UIElement Content => content;
}
