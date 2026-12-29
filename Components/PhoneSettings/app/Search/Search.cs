/*++

Module Name:

    Search.cs

Abstract:

    Finds settings, groups and pages by what was typed.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

namespace CallsSettingsApp;

/// <summary>
/// The search data of the original Settings app: which page, setting and group belongs to which text and keywords.
/// Search.txt is made from the AllSystemSettings_*.xml files of the builds by New-Texts.ps1. Windows itself did the matching
/// there; here every word that was typed has to be the start of a word of the text or of the keywords.
/// </summary>
internal static class Search
{
    private static List<SearchResult> index = [];

    // They only lead somewhere when there is more than one SIM. Left out until the settings themselves say so, which is asked
    // with the first search: the answer can take a second, and nothing else needs it.
    private static readonly string[] DualSim =
    [
        "SystemSettings_Messaging_Sim1Navigation",
        "SystemSettings_Messaging_Sim2Navigation",
    ];
    private static volatile string[]? hidden;

    // What the builds have no entry for. It is found by the texts of the setting itself.
    private static readonly (
        string Page,
        string? Below,
        string Setting,
        string Group,
        string Text
    )[] Added =
    [
        (
            "Phone",
            null,
            "SystemSettings_Calls_Backup_ToggleCallHistoryBackup",
            "SettingsGroupCallsBackup",
            "SystemSettings_Calls_Backup_ToggleCallHistoryBackup_Description"
        ),
        (
            "Phone",
            null,
            "SystemSettings_Calls_Backup_ToggleCallFavoritesBackup",
            "SettingsGroupCallsBackup",
            "SystemSettings_Calls_Backup_ToggleCallFavoritesBackup_Description"
        ),
        (
            "Phone",
            "PhoneDefaultApps",
            "SystemSettings_Calls_Other_VideoUpgradePicker",
            "SettingsGroupCallsDefaultAppsCalling",
            "SystemSettings_Calls_Other_VideoUpgradePicker"
        ),
        (
            "Phone",
            "PhoneDefaultApps",
            OwnSetting.RecordingApplication,
            "SettingsGroupCallsDefaultAppsCalling",
            "SystemSettings_Calls_Other_RecordingApplicationPicker"
        ),
    ];

    public static void Load(string folder)
    {
        string file = Path.Combine(folder, "Search.txt");
        if (!File.Exists(file))
        {
            return;
        }
        foreach (string[] line in File.ReadLines(file).Select(line => line.Split('|')))
        {
            // What a page here doesn't have can't be opened.
            Page? page = PageCatalog
                .Navigation.SelectMany(category => category.Pages)
                .Select(place => PageCatalog.Get(place.Name))
                .FirstOrDefault(page => page.Title == line[0] + "/DisplayName");
            if (
                page == null
                || line[1].Length > 0
                    && !page.Groups.Any(group => group.Entries.Any(entry => entry.Id == line[1]))
            )
            {
                continue;
            }
            string[] names = line[4].Split(';');
            if (Texts.Find($"SearchResources/{names[0]}/Description") is not { } text)
            {
                continue;
            }
            string words = string.Join(
                ' ',
                names.SelectMany(name =>
                    new[]
                    {
                        Texts.Find($"SearchResources/{name}/Description"),
                        Texts.Find($"SearchResources/{name}/HighKeywords"),
                    }
                )
            );
            index.Add(
                new SearchResult(
                    page,
                    line[1].Length > 0 ? line[1] : null,
                    line[2].Length > 0 ? line[2] : null,
                    line[3],
                    text,
                    Split(text),
                    Split(words)
                )
            );
        }
        foreach (var (page, below, setting, group, name) in Added)
        {
            string text = Texts.Find(name + "/DisplayName") ?? "";
            string words =
                $"{text} {Texts.Find(setting + "/DisplayName")} {Texts.Find(group + "/DisplayName")}";
            index.Add(
                new SearchResult(
                    PageCatalog.Get(page),
                    setting,
                    group,
                    "\uE717",
                    text,
                    Split(text),
                    Split(words),
                    below == null ? null : PageCatalog.Get(below)
                )
            );
        }
    }

    public static List<SearchResult> Find(string query)
    {
        string[] typed = query.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
        if (typed.Length == 0)
        {
            return [];
        }
        if (hidden == null)
        {
            hidden = DualSim;
            SettingsThread.Post(() => hidden = DualSim.Where(id => !IsApplicable(id)).ToArray());
        }
        // Best first: found by the text itself, then pages before groups and groups before settings, then in the order of the pages.
        return index
            .Where(result => !hidden.Contains(result.Setting) && Match(typed, result.Words))
            .OrderBy(result => Match(typed, result.TextWords) ? 0 : 1)
            .ThenBy(result =>
                result.Setting != null ? 2
                : result.Group != null ? 1
                : 0
            )
            .ToList();
    }

    private static bool IsApplicable(string id)
    {
        if (SettingsLibrary.GetSetting(id, out SettingItem? item) < 0 || item == null)
        {
            return false;
        }
        bool applicable = item.GetIsApplicable(out bool value) >= 0 && value;
        item.Close();
        return applicable;
    }

    private static bool Match(string[] typed, string[] words) =>
        typed.All(part =>
            words.Any(word => word.StartsWith(part, StringComparison.CurrentCultureIgnoreCase))
        );

    /// <summary>"Wi-Fi" is found by "wifi", "wi-fi" and "fi".</summary>
    private static string[] Split(string text) =>
        text.Split(
                [' ', ';', ',', '.', '(', ')', '&', '/', '\u00A0'],
                StringSplitOptions.RemoveEmptyEntries
            )
            .SelectMany(word =>
                word.Contains('-')
                    ? word.Split('-', StringSplitOptions.RemoveEmptyEntries)
                        .Append(word)
                        .Append(word.Replace("-", ""))
                    : [word]
            )
            .ToArray();
}
