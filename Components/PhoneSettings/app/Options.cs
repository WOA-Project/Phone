/*++

Module Name:

    Options.cs

Abstract:

    The command line of the app.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;

namespace CallsSettingsApp;

/// <summary>
/// --page name or ms-settings: address (or just the address), --read-only (nothing is written), --modules folder, --theme light|dark, --show-all (also what doesn't
/// apply here), --dump file (writes what the pages show, then closes),
/// --search text (opens the results),
/// --look 10|11 (for tests: the look of the other Windows), --background (for tests: off the screen and without taking the focus)
/// </summary>
internal sealed record Options(
    bool ReadOnly,
    string Modules,
    string? Page,
    string? Theme,
    bool ShowAll,
    string? Dump,
    bool Background = false,
    string? Look = null,
    string? Search = null
)
{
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
        while (queue.TryDequeue(out string? argument))
        {
            options = argument.ToLowerInvariant() switch
            {
                "--read-only" => options with { ReadOnly = true },
                "--background" => options with { Background = true },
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
                var address when address.StartsWith("ms-settings:") => options with
                {
                    Page = address,
                },
                _ => options,
            };
        }
        return options;
    }
}
