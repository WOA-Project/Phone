/*++

Module Name:

    NavigationItems.cs

Abstract:

    What the search box and the path above a page show.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace CallsSettingsApp;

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
