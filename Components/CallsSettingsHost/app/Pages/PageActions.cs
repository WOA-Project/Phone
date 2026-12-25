/*++

Module Name:

    PageActions.cs

Abstract:

    What the buttons and links of a page do: open pages and show dialogs.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

/// <summary>What the buttons and links of a page can ask for.</summary>
internal static class PageActions
{
    public static MainWindow Window { get; set; } = null!;

    /// <summary>
    /// Opens the page of an entry. The pages of a SIM, an access point or another entry get their settings from the
    /// database of that entry.
    /// </summary>
    public static async void Open(SettingNode source, string? name)
    {
        if (source.Entry.Address != null)
        {
            await Windows.System.Launcher.LaunchUriAsync(new Uri(source.Entry.Address));
            return;
        }
        if (source.Entry.Id.StartsWith(OwnSetting.VoicemailSetup, StringComparison.Ordinal))
        {
            if (await source.ReadAsync("Address") is string address)
            {
                await Windows.System.Launcher.LaunchUriAsync(new Uri(address));
            }
            return;
        }
        name ??= source.Entry.Page;
        if (name == null)
        {
            return;
        }
        SettingsDatabase? database = await source.GetDatabaseAsync(
            name == "ESim" ? "ESimSettingDataBase" : "DynamicSettingsDatabaseValue"
        );
        string title = name switch
        {
            "CellularSim" or "ESim" => source["SIMSettingTitle"] as string,
            "WiFiCallingConfig" => source["WiFiCallingConfigurationLink"] as string
                ?? "WiFiCallingConfigLink/Content",
            "Apn" or "Plmn" => source["Title"] as string ?? source["Description"] as string,
            _ when source.Entry.Template == "CallsLaunchSubPageButtonTemplate" => source["Value"]
                as string,
            _ => PageCatalog.Get(name).Title ?? source["Description"] as string,
        } ?? "";
        Window.Open(name, Texts.Find(title) ?? Texts.Resolve(title), database);
    }

    /// <summary>A dialog of a setting. The setting decides what it shows and what its buttons say and do.</summary>
    public static async void ShowDialog(SettingNode node, string uid)
    {
        string template = node.Entry.Dialog ?? "";
        bool editor =
            template
            is "MobileBroadbandAPNEditorDialogTemplate"
                or "MobileBroadbandSavePLMNDialogTemplate";
        bool dialogEnds = uid == "NetworkConnection"; // OK ends these; in the others the setting goes on to its next step
        var dialog = new ContentDialog
        {
            XamlRoot = Window.Content.XamlRoot,
            RequestedTheme = ((FrameworkElement)Window.Content).ActualTheme,
            DefaultButton = ContentDialogButton.Primary,
            Content = new ScrollViewer
            {
                Content = new ContentPresenter
                {
                    Content = node,
                    ContentTemplate = Application.Current.Resources[template] as DataTemplate,
                    MinWidth = 280,
                },
            },
        };

        string Named(params string[] names) =>
            names
                .Select(name => node[name] as string)
                .FirstOrDefault(text => !string.IsNullOrEmpty(text))
                is { } text
                ? Texts.Resolve(text)
                : "";
        void Update()
        {
            switch (uid)
            {
                case "NetworkConnection":
                    bool busy = node["IsUpdating"] is true;
                    bool canFinish =
                        !busy
                        && (
                            template != "MobileBroadbandManualNetworkSelectionDialogTemplate"
                            || node["IsNetworkSelected"] is true
                        );
                    dialog.PrimaryButtonText = busy
                        ? ""
                        : Texts.Find("NetworkConnectionOKButton/Content");
                    dialog.IsPrimaryButtonEnabled = canFinish;
                    dialog.SecondaryButtonText =
                        template == "MobileBroadbandAPNEditorDialogTemplate" || editor && !busy
                            ? ""
                            : Texts.Find("NetworkConnectionCancelButton/Content");
                    break;
                case "SimPinDialog" or "SimImportContactsDialog":
                    dialog.PrimaryButtonText = Texts.Find(uid + "/PrimaryButtonText");
                    dialog.IsPrimaryButtonEnabled = node["IsFinishEnabled"] is true;
                    dialog.SecondaryButtonText = Texts.Find(uid + "/SecondaryButtonText");
                    dialog.IsSecondaryButtonEnabled = node["IsCancelEnabled"] is not false;
                    break;
                case "WiFiCalling":
                    dialog.PrimaryButtonText = node["NextButtonVisibility"] is true
                        ? Named("NextButtonText", "PrimaryButtonText")
                        : "";
                    dialog.SecondaryButtonText = node["CancelButtonVisibility"] is not false
                        ? Named("CancelButtonText", "SecondaryButtonText")
                        : "";
                    break;
                default:
                    dialog.PrimaryButtonText = node["PrimaryButtonVisible"] is true
                        ? Named("PrimaryButtonDescription", "RemoveConfigPrimaryButtonDescription")
                        : "";
                    dialog.SecondaryButtonText = node["SecondaryButtonVisible"] is not false
                        ? Named(
                            "SecondaryButtonDescription",
                            "RemoveConfigSecondaryButtonDescription"
                        )
                        : "";
                    break;
            }
        }

        dialog.PrimaryButtonClick += (_, e) =>
        {
            // A box passes its text on when it has lost the focus. With Enter, or a screen reader, that would be too late.
            Commit((DependencyObject)dialog.Content);
            bool done = dialogEnds || node["EnterFinalState"] is true;
            if (template == "MobileBroadbandAPNEditorDialogTemplate")
            {
                node.Cancel(); // has been saved by now
            }
            else
            {
                node.Invoke();
            }
            e.Cancel = !done;
        };
        dialog.SecondaryButtonClick += (_, _) => node.Cancel();
        System.ComponentModel.PropertyChangedEventHandler changed = (_, _) => Update();
        node.PropertyChanged += changed;
        Update();
        try
        {
            ContentDialogResult result = await dialog.ShowAsync();
            if (result == ContentDialogResult.None)
            {
                node.Cancel(); // Esc
            }
            if (editor && result == ContentDialogResult.Primary)
            {
                Window.GoBack();
            }
        }
        catch (System.Runtime.InteropServices.COMException) { } // another dialog is open
        finally
        {
            node.PropertyChanged -= changed;
        }
    }

    /// <summary>The same for a button on a page: a screen reader presses it without moving the focus out of the box.</summary>
    public static void CommitFocused()
    {
        if (
            Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(Window.Content.XamlRoot)
            is TextBox box
        )
        {
            Commit(box);
        }
    }

    private static void Commit(DependencyObject parent)
    {
        if (parent is TextBox box)
        {
            box.GetBindingExpression(TextBox.TextProperty)?.UpdateSource();
            return;
        }
        for (int i = 0; i < Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChildrenCount(parent); i++)
        {
            Commit(Microsoft.UI.Xaml.Media.VisualTreeHelper.GetChild(parent, i));
        }
    }

    /// <summary>LTE video calls can cost extra. The original page says so when they are turned on.</summary>
    public static async void ShowVideoCharges(SettingNode node)
    {
        if (await node.ReadAsync("CheckBoxValue") is true)
        {
            return;
        }
        var again = new CheckBox
        {
            Content = Texts.Find("SystemSettings_Calls_Calls_LTEVideoCharges_CheckBox/Text"),
        };
        var panel = new StackPanel { Spacing = 12 };
        panel.Children.Add(
            new TextBlock
            {
                Text = Texts.Find("SystemSettings_Calls_Calls_LTEVideoCharges_Message/Text"),
                TextWrapping = TextWrapping.Wrap,
            }
        );
        panel.Children.Add(again);
        var dialog = new ContentDialog
        {
            XamlRoot = Window.Content.XamlRoot,
            RequestedTheme = ((FrameworkElement)Window.Content).ActualTheme,
            Title = Texts.Find("SystemSettings_Calls_Calls_LTEVideoCharges_Title"),
            Content = panel,
            CloseButtonText = Texts.Find(
                "SystemSettings_Calls_Calls_LTEVideoCharges_Close/Content"
            ),
        };
        await dialog.ShowAsync();
        if (again.IsChecked == true)
        {
            node["CheckBoxValue"] = true;
        }
    }
}
