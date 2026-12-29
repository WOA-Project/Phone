/*++

Module Name:

    Shell.Dump.cs

Abstract:

    Writes down what all pages show, for --dump.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml;
using Windows.UI.Xaml.Automation;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;

namespace PhoneSettings;

public sealed partial class Shell
{
    /// <summary>Opens the pages one after the other and writes down what they show.</summary>
    private async Task DumpAsync()
    {
        var lines = new List<string> { $"COM security 0x{ComSecurity.Result:X8}" };
        IEnumerable<string> names =
            options.Page != null
                ? [(PageCatalog.Find(options.Page) ?? PageCatalog.Get("Phone")).Name]
                : PageCatalog
                    .Navigation.Reverse()
                    .SelectMany(category => category.Pages)
                    .Select(page => page.Name)
                    .Concat([
                        "TextReply",
                        "PhoneDefaultApps",
                        "AudioRouting",
                        "PhoneAdvanced1",
                        "EmergencyAlerts",
                        "WiFiCallingConfig",
                    ]);
        foreach (string name in names)
        {
            Open(name, name, null);
            var page = (PageView)Top;
            do
            {
                await Task.Delay(300);
                await SettingsThread.Run(() => 0);
            } while (page.Nodes.Any(node => !node.IsLoaded));
            await Task.Delay(500);
            lines.Add($"== {name}");
            foreach (SettingNode node in page.Nodes)
            {
                lines.AddRange(node.Dump(""));
            }
            File.WriteAllLines(options.Dump!, lines);
            views.Pop().Close();
        }
        Application.Current.Exit();
    }
}
