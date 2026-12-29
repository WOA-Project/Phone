/*++

Module Name:

    Options.cs

Abstract:

    The command line of the app.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/


namespace PhoneSettings;

/// <summary>
/// --page name or ms-settings: address (or just the address), --read-only (nothing is written), --modules folder, --theme light|dark, --show-all (also what doesn't
/// apply here), --dump file (writes what the pages show, then closes),
/// --search text (opens the results),
/// duowoa-phonesettings: address (the app's own, from a link or notification; the same names as ms-settings:),
/// --look 10|11 (for tests: the look of the other Windows)
/// </summary>
internal sealed record Options(
    bool ReadOnly,
    string Modules,
    string? Page,
    string? Theme,
    bool ShowAll,
    string? Dump,
    string? Look = null,
    string? Search = null
)
{
    private const string OwnAddress = "duowoa-phonesettings:";
    private const string WindowsAddress = "ms-settings:";

    /// <summary>The words of a command line; those with spaces are in quotation marks.</summary>
    public static IEnumerable<string> Split(string line) =>
        System
            .Text.RegularExpressions.Regex.Matches(line, "\"([^\"]*)\"|\\S+")
            .Select(word => word.Groups[1].Success ? word.Groups[1].Value : word.Value);

    public static Options Parse(IEnumerable<string> arguments)
    {
        var options = new Options(
            false,
            Path.Combine(AppContext.BaseDirectory, "modules"),
            null,
            null,
            false,
            null
        );
        var queue = new Queue<string>(arguments);

        // Anyone can open an address, a website too, so it only ever chooses the page.
        if (
            queue.TryPeek(out string? link)
            && link.StartsWith(OwnAddress, StringComparison.OrdinalIgnoreCase)
        )
        {
            return options with { Page = WindowsAddress + link[OwnAddress.Length..].Trim('/') };
        }

        while (queue.TryDequeue(out string? argument))
        {
            options = argument.ToLowerInvariant() switch
            {
                "--read-only" => options with { ReadOnly = true },
                "--show-all" => options with { ShowAll = true },
                "--modules" when queue.TryDequeue(out string? folder) => options with
                {
                    Modules = Path.GetFullPath(folder),
                },
                "--page" when queue.TryDequeue(out string? page) => options with { Page = page },
                "--theme" when queue.TryDequeue(out string? theme) => options with
                {
                    Theme = theme,
                },
                "--search" when queue.TryDequeue(out string? search) => options with
                {
                    Search = search,
                },
                "--look" when queue.TryDequeue(out string? look) => options with { Look = look },
                "--dump" when queue.TryDequeue(out string? file) => options with
                {
                    Dump = Path.GetFullPath(file),
                },
                var address when address.StartsWith(WindowsAddress) => options with
                {
                    Page = address,
                },
                _ => options,
            };
        }
        return options;
    }
}
