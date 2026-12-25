/*++

Module Name:

    SearchResult.cs

Abstract:

    One entry of the search index.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

namespace CallsSettingsApp;

/// <param name="Setting">The setting it leads to, or null for a group or a page.</param>
/// <param name="Words">What it is found by: its text and the keywords.</param>
/// <param name="Below">The page below Page that has the setting.</param>
internal sealed record SearchResult(
    Page Page,
    string? Setting,
    string? Group,
    string Glyph,
    string Text,
    string[] TextWords,
    string[] Words,
    Page? Below = null
)
{
    public override string ToString() => Text; // for screen readers
}
