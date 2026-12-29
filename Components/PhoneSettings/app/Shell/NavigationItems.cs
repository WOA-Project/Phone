/*++

Module Name:

    NavigationItems.cs

Abstract:

    What the search box and the path above a page show.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Automation;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;

namespace PhoneSettings;

/// <summary>One line below the search box. Without a result it leads to all results.</summary>
public sealed record Suggestion(string Glyph, string Text, object? Target)
{
    internal SearchResult? Result => (SearchResult?)Target;

    public override string ToString() => Text;
}

/// <summary>One part of the way to a page. The bar doesn't shorten the last one, so that wraps.</summary>
public sealed record PathPart(string Title, double Width)
{
    public override string ToString() => Title;
}
