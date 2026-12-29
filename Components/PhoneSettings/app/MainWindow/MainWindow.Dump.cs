/*++

Module Name:

    MainWindow.Dump.cs

Abstract:

    Writes down what all pages show, for --dump.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;

namespace CallsSettingsApp;

public sealed partial class MainWindow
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
        Close();
    }
}
