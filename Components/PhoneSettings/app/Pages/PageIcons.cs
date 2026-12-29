/*++

Module Name:

    PageIcons.cs

Abstract:

    The icons of the settings in the look of Windows 11.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace CallsSettingsApp;

/// <summary>
/// The icons of the cards in the look of Windows 11. Where its Settings app has the same setting, or one about the same thing,
/// this is its icon. Like there, the page of a SIM has only the one for the metered connection, and entries of lists,
/// numbers to read and buttons without a card have none. The original pages have no icons, and so has the look of Windows 10.
/// </summary>
internal static class Icons
{
    // By the name of the setting without its prefix and without the number of the SIM.
    private static readonly Dictionary<string, string> Glyphs = new()
    {
        ["Calls_Voicemail_ToggleDefaultNumber"] = "\uE77C",
        ["Calls_Voicemail_EditVoicemailNumber"] = "\uE75F",
        ["Calls_Voicemail_ToggleVisualVoicemail"] = "\uE8FD",
        [OwnSetting.VoicemailSetup] = "\uE8FD",
        ["Calls_Calls_CallerIdPicker"] = "\uE779",
        ["Calls_Calls_ToggleCallForwarding"] = "\uE7F2",
        ["Calls_Calls_EditCallForwardingNumber"] = "\uE75F",
        ["Calls_DualSim_LaunchSim1Page"] = "\uED2A",
        ["Calls_DualSim_LaunchSim2Page"] = "\uED2A",
        ["Calls_Calls_ToggleLTEVideoCalling"] = "\uE714",
        ["Calls_Calls_ToggleVideoCapability"] = "\uE714",
        ["Calls_Other_ToggleTextReply"] = "\uE8BD",
        ["Calls_Other_LaunchTextReplyPage"] = "\uE70F",
        ["Calls_Other_ToggleLongTone"] = "\uE75F",
        ["Calls_Other_ToggleInternationalAssist"] = "\uE774",
        ["Calls_DefaultApps_LaunchChooseAppsSettings"] = "\uECAA",
        ["Calls_AudioRouting_LaunchEditARSettings"] = "\uE767",
        ["Calls_SIM_LaunchCellularSettings"] = "\uE904",
        ["Calls_Backup_ToggleCallHistoryBackup"] = "\uE81C",
        ["Calls_Backup_ToggleCallFavoritesBackup"] = "\uE734",
        ["Calls_Advanced_LaunchAdvanced"] = "\uE713",
        ["Calls_CallTransfer_Toggle"] = "\uE8AB",
        ["Calls_DefaultApps_SpamFilterPicker"] = "\uE8F8",
        ["Calls_DefaultApps_CallerIdPicker"] = "\uE779",
        ["Calls_Other_VideoUpgradePicker"] = "\uE714",
        ["Calls_Other_RecordingApplicationPicker"] = "\uE7C8",
        ["Calls_AudioRouting_Picker"] = "\uE767",
        ["Calls_AudioRouting_Toggle"] = "\uE717",
        ["Messaging_CloudMessage"] = "\uE895",
        ["Messaging_SmsDeliveryNotify"] = "\uE930",
        ["Messaging_MmsDeliveryNotify"] = "\uE930",
        ["Messaging_MmsAcknowledgement"] = "\uE8FB",
        ["Messaging_AllowMmsIfDataIsOff"] = "\uE870",
        ["Messaging_AllowMmsIfDataIsOffWhileRoaming"] = "\uE774",
        ["Messaging_GroupText"] = "\uE716",
        ["Messaging_AutoDownload"] = "\uE896",
        ["Messaging_SmsCenterNumber"] = "\uE75F",
        ["Messaging_EmergencyAlertsNavigation"] = "\uE7BA",
        ["Messaging_RcsEnabled"] = "\uE8F2",
        ["Messaging_RcsSendReadReceipt"] = "\uE890",
        ["Messaging_RcsFileTransferAutoAccept"] = "\uE8E5",
        ["Messaging_RcsFileTransferAutoAcceptWhileRoaming"] = "\uE774",
        ["Messaging_RcsIdentity"] = "\uE75F",
        ["Messaging_Sim1Navigation"] = "\uED2A",
        ["Messaging_Sim2Navigation"] = "\uED2A",
        ["Messaging_CellularSimNavigation"] = "\uE904",
        ["Messaging_DefaultAppSelection"] = "\uE8BD",
        ["DataUsage_WifiFailOver"] = "\uE870",
        ["Connections_MobileBroadband_SetMeteredConnection"] = "\uEC4A",
        ["WiFiCalling_Connections"] = "\uEBD9",
        ["Connections_MobileBroadband_IMSRoaming"] = "", // its template has the icon that it has on the Cellular page
    };

    private static string? Of(string id)
    {
        string name = id.StartsWith("SystemSettings_", StringComparison.Ordinal)
            ? id["SystemSettings_".Length..]
            : id;
        if (
            name.EndsWith("_Sim1", StringComparison.Ordinal)
            || name.EndsWith("_Sim2", StringComparison.Ordinal)
        )
        {
            name = name[..^5];
        }
        return Glyphs.GetValueOrDefault(name) ?? Glyphs.GetValueOrDefault(name.TrimEnd('1', '2'));
    }

    /// <summary>Gives the first card of a setting its icon.</summary>
    public static void Put(SettingNode node, FrameworkElement element)
    {
        if (Of(node.Entry.Id) is { } glyph)
        {
            Put(element, glyph);
        }
    }

    private static bool Put(UIElement element, string glyph)
    {
        switch (element)
        {
            case SettingRow row:
                row.Icon = glyph;
                return true;
            case HyperlinkButton link:
                link.Tag = glyph;
                return true; // read by the style PageNavigation
            case Panel panel:
                return panel.Children.Any(child => Put(child, glyph));
            default:
                return false;
        }
    }
}
