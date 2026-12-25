/*++

Module Name:

    View.cs

Abstract:

    What the window can show: a title and its content.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

/// <summary>What the window can show: the home page, a category, the results of a search or a page with settings.</summary>
internal abstract class View(string title)
{
    public string Title { get; } = title;
    public abstract UIElement Content { get; }

    /// <summary>Where it was scrolled to when another view was opened on top.</summary>
    public double Offset { get; set; }

    public virtual void Close() { }

    /// <summary>A category, page or result to click on.</summary>
    protected static Button Row(string glyph, string title, string? description, Action open)
    {
        var icon = new FontIcon
        {
            Glyph = glyph,
            Style = Appearance.Style(description != null ? "TileIcon" : "IconText"),
            Margin = new Thickness(0, 0, 16, 0),
        };
        if (description == null)
        {
            icon.FontSize = 20;
        }
        if (Appearance.IsWindows11)
        {
            icon.Width = 24;
            icon.Margin = new Thickness(0, 0, 18, 0);
        }
        AutomationProperties.SetAccessibilityView(
            icon,
            Microsoft.UI.Xaml.Automation.Peers.AccessibilityView.Raw
        );
        var text = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        text.Children.Add(new TextBlock { Text = title, TextWrapping = TextWrapping.Wrap });
        if (description != null)
        {
            text.Children.Add(
                new TextBlock { Text = description, Style = Appearance.Style("SecondaryText") }
            );
        }
        Grid.SetColumn(text, 1);
        var row = new Grid
        {
            ColumnDefinitions =
            {
                new ColumnDefinition { Width = GridLength.Auto },
                new ColumnDefinition(),
            },
            Children = { icon, text },
        };
        var button = new Button { Content = row, Style = Appearance.Style("ListButton") };
        AutomationProperties.SetName(button, title);
        button.Click += (_, _) => open();
        return button;
    }
}
