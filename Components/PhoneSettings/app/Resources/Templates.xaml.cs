/*++

Module Name:

    Templates.xaml.cs

Abstract:

    What the templates of the pages react to.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

public sealed partial class Templates : ResourceDictionary
{
    public Templates()
    {
        MergedDictionaries.Add(Appearance.Load()); // the templates name the styles of the look
        InitializeComponent();
    }

    /// <summary>The selected entry of a list shows its buttons.</summary>
    private void OnEntrySelected(object sender, SelectionChangedEventArgs e)
    {
        foreach (SettingNode node in e.RemovedItems.OfType<SettingNode>())
        {
            node.IsSelected = false;
        }
        foreach (SettingNode node in e.AddedItems.OfType<SettingNode>())
        {
            node.IsSelected = true;
        }
    }

    /// <summary>Puts a list of properties on the clipboard.</summary>
    private void OnCopyList(object sender, RoutedEventArgs e)
    {
        if (
            (sender as FrameworkElement)?.DataContext is not SettingNode node
            || node["Value"] is not List<object> list
        )
        {
            return;
        }
        var text = new Windows.ApplicationModel.DataTransfer.DataPackage();
        text.SetText(
            string.Concat(
                list.OfType<SettingNode>()
                    .Select(line =>
                        $"{Texts.Resolve(line["Description"] as string ?? "")}\t{Texts.Resolve(line["Value"] as string ?? "")}\r\n"
                    )
            )
        );
        Windows.ApplicationModel.DataTransfer.Clipboard.SetContent(text);
    }

    // Toggled also comes when the value is only being shown. Then the switch doesn't have the focus.
    private static SettingNode? TurnedOnByUser(object sender) =>
        sender
            is ToggleSwitch
            {
                IsOn: true,
                FocusState: not FocusState.Unfocused,
                DataContext: SettingNode node
            }
            ? node
            : null;

    private void OnWiFiCallingToggled(object sender, RoutedEventArgs e)
    {
        if (TurnedOnByUser(sender) is { } node)
        {
            PageActions.ShowDialog(node, "WiFiCalling");
        }
    }

    private void OnVideoCallingToggled(object sender, RoutedEventArgs e)
    {
        if (TurnedOnByUser(sender) is { } node)
        {
            PageActions.ShowVideoCharges(node);
        }
    }
}
