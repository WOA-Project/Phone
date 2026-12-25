/*++

Module Name:

    PageModel.cs

Abstract:

    What a page consists of: categories, pages, groups and entries.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

namespace CallsSettingsApp;

/// <summary>When a group disappears: with its first setting, once none of its settings is left, or when its first setting says so.</summary>
internal enum Collapse
{
    First,
    All,
    Flag,
}

/// <param name="Uid">Text of the page for this setting. Without it the setting describes itself.</param>
/// <param name="Template">Key in Templates.xaml. Without it the type of the setting decides.</param>
/// <param name="Dialog">Template of the dialog that the setting opens.</param>
/// <param name="Page">The page that the setting leads to.</param>
/// <param name="Under">For a text about another setting, a part of the name of that one. In the look of Windows 11 the text is in its card.</param>
internal sealed record Entry(
    string Id,
    string? Uid = null,
    string? Template = null,
    string? Dialog = null,
    string? Page = null,
    string? Address = null,
    bool HandlerRequired = true,
    string? Under = null
);

/// <param name="NewUid">Text of the group in the look of Windows 11, if it differs.</param>
internal sealed record Group(
    string? Uid,
    Collapse Collapse,
    Entry[] Entries,
    string? NewUid = null
);

/// <param name="Addresses">The ms-settings: names of the page. Apps that extend a page name it by them, and --page takes them.</param>
/// <param name="Feedback">The place for this page in the Feedback Hub.</param>
internal sealed record Page(
    string Name,
    string? Title,
    Group[] Groups,
    string[]? Addresses = null,
    int Feedback = 0
);

/// <param name="Uid">Text of the category.</param>
internal sealed record Category(
    string Uid,
    string Glyph,
    string Icon,
    (string Name, string Glyph)[] Pages
)
{
    public string Title => Texts.Find(Uid + "/DisplayName") ?? "";
}
