/*++

Module Name:

    CategoryView.cs

Abstract:

    The pages of a category.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

/// <summary>The pages of a category.</summary>
internal sealed class CategoryView : View
{
    private readonly StackPanel content = new() { Padding = new Thickness(0, 0, 0, 24) };

    public CategoryView(Category category, Action<string> open, AutoSuggestBox? search)
        : base(category.Title)
    {
        Category = category;
        if (search != null)
        {
            var title = new TextBlock
            {
                Text = category.Title,
                Style = Appearance.Style("GroupTitle"),
                Margin = new Thickness(12, 20, 0, 12),
            };
            AutomationProperties.SetHeadingLevel(
                title,
                Microsoft.UI.Xaml.Automation.Peers.AutomationHeadingLevel.Level1
            );
            content.Children.Add(search);
            content.Children.Add(title);
        }
        foreach ((string name, string glyph) in category.Pages)
        {
            content.Children.Add(
                Row(glyph, Texts.Find(PageCatalog.Get(name).Title!) ?? "", null, () => open(name))
            );
        }
    }

    public Category Category { get; }
    public override UIElement Content => content;
}
