/*++

Module Name:

    PageCatalog.cs

Abstract:

    The table of all pages with their settings, texts and templates.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

namespace PhoneSettings;

/// <summary>
/// The pages of the Settings app: order, groups, texts and templates as in the compiled pages of the builds.
/// Phone and Messaging follow 19041, Cellular &amp; SIM and Wi-Fi calling follow 18362. What only the other of the two has is
/// in its place there: the links to the SIM settings from 18362, the access point groups, the properties and the use of
/// cellular data instead of Wi-Fi from 19041.
/// The app for video calls is on the page where 17134 has it. No build has a page for the backup of calls, the app for
/// recorded calls and the lines about what isn't available; their places are the choice of this app.
/// </summary>
internal static class PageCatalog
{
    public const string ExtensionApps = "SystemSettings_SettingsExtensibility_ExtensionAppList";

    public static Page Get(string name) => All.First(page => page.Name == name);

    /// <summary>The page with this name or ms-settings: address. An address can belong to two pages; it opens the one named last.</summary>
    public static Page? Find(string name) =>
        All.LastOrDefault(page =>
            string.Equals(page.Name, name, StringComparison.OrdinalIgnoreCase)
            || page.Addresses?.Contains(name.TrimEnd('/'), StringComparer.OrdinalIgnoreCase) == true
        );

    /// <summary>The title of a page without one is the text of the link to it.</summary>
    public static string? TitleOf(Page page) =>
        page.Title
        ?? (
            All.SelectMany(other => other.Groups)
                .SelectMany(group => group.Entries)
                .FirstOrDefault(entry => entry.Page == page.Name && entry.Uid != null)
                ?.Uid
                is { } uid
                ? uid + "/DisplayName"
                : null
        );

    /// <summary>
    /// The categories of the original app that have a page here, with their icons, in its order. All three builds agree:
    /// Phone, Messaging and About are at the end of System, Cellular &amp; SIM and Wi-Fi calling in Network &amp; Internet.
    /// </summary>
    public static readonly Category[] Navigation =
    [
        new(
            "SettingsPageGroupPCSystem",
            "\uE770",
            "System",
            [("Phone", "\uE717"), ("Messaging", "\uE8BD"), ("About", "\uE946")]
        ),
        new(
            "SettingsPageGroupNetwork",
            "\uE774",
            "Network",
            [("Cellular", "\uE904"), ("WiFiCalling", "\uEBD9")]
        ),
    ];

    public static Category? CategoryOf(string name) =>
        Navigation.FirstOrDefault(category => category.Pages.Any(page => page.Name == name));

    private static readonly Page[] All =
    [
        new(
            "Phone",
            "SettingsPageCalls/DisplayName",
            [
                new(
                    "SettingsGroupCallsMyPhoneNumber",
                    Collapse.All,
                    [new("SystemSettings_Calls_DisplayPhoneNumber_Sim1")]
                ),
                new(
                    "SettingsGroupCallsVoicemail",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Voicemail_ToggleDefaultNumber_Sim1",
                            Uid: "SystemSettings_Calls_Voicemail_ToggleDefaultNumber",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_EditVoicemailNumber_Sim1",
                            Uid: "SystemSettings_Calls_Voicemail_EditVoicemailNumber",
                            Template: "CallsNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_VoicemailError_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "Voicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_ToggleVisualVoicemail_Sim1",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            OwnSetting.VoicemailSetup + "_Sim1",
                            Template: "VoicemailSetupTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_CallVoicemail_Sim1",
                            Uid: "SystemSettings_Calls_Voicemail_CallVoicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_VisualVoicemailError_Sim1",
                            Template: "DisplayStringNoConverterSettingTemplate",
                            Under: "VisualVoicemail"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsCalls",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Sim1",
                            Uid: "SystemSettings_Calls_Calls_CallerIdPicker",
                            Template: "CallsListTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Status_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallerIdPicker"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Error_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallerIdPicker"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleCallForwarding_Sim1",
                            Uid: "SystemSettings_Calls_Calls_ToggleCallForwarding",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_EditCallForwardingNumber_Sim1",
                            Uid: "SystemSettings_Calls_Calls_EditCallForwardingNumber",
                            Template: "CallsNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingStatus_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallForwarding"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingError_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallForwarding"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingTryAgain_Sim1",
                            Template: "CallsActionSettingTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsCalls",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_DualSim_LaunchSim1Page",
                            Template: "CallsLaunchSubPageButtonTemplate",
                            Page: "PhoneSim1"
                        ),
                        new(
                            "SystemSettings_Calls_DualSim_LaunchSim2Page",
                            Template: "CallsLaunchSubPageButtonTemplate",
                            Page: "PhoneSim2"
                        ),
                    ],
                    NewUid: "SettingsGroupCallsDualSim"
                ), // the original pages show "Calls" twice and leave this text of theirs unused
                new(
                    "SettingsGroupCallsLTEVideo",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Sim1",
                            Template: "CallsLTEVideoToggleTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Description_Sim1",
                            Under: "ToggleLTEVideoCalling"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Error_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "ToggleLTEVideoCalling"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsVideoCapability",
                    Collapse.First,
                    [
                        new("SystemSettings_Calls_Calls_ToggleVideoCapability_Sim1"),
                        new(
                            "SystemSettings_Calls_Calls_ToggleVideoCapability_Description_Sim1",
                            Under: "ToggleVideoCapability"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsTextReply",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Other_ToggleTextReply",
                            Uid: "SystemSettings_Calls_Other_ToggleTextReply"
                        ),
                        new(
                            "SystemSettings_Calls_Other_LaunchTextReplyPage",
                            Uid: "SystemSettings_Calls_Other_LaunchTextReplyPage",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "TextReply",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsDialing",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Other_ToggleLongTone",
                            Uid: "SystemSettings_Calls_Other_ToggleLongTone"
                        ),
                        new(
                            "SystemSettings_Calls_Other_ToggleInternationalAssist",
                            Uid: "SystemSettings_Calls_Other_ToggleInternationalAssist"
                        ),
                        new(
                            "SystemSettings_Calls_Other_ToggleInternationalAssist_Description",
                            Uid: "SystemSettings_Calls_Other_ToggleInternationalAssist_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false,
                            Under: "ToggleInternationalAssist"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsDefaultApps",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_DefaultApps_Description",
                            Uid: "SystemSettings_Calls_DefaultApps_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                        new(
                            "SystemSettings_Calls_DefaultApps_LaunchChooseAppsSettings",
                            Uid: "SystemSettings_Calls_CallChooseAppHyperLink",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "PhoneDefaultApps",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsAudioRouting",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_AudioRouting_Description",
                            Uid: "SystemSettings_Calls_AudioRouting_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                        new(
                            "SystemSettings_Calls_AudioRouting_LaunchEditARSettings",
                            Uid: "SettingsPageCallsAudioRouting",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "AudioRouting",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsSim",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_SIM_LaunchCellularSettings",
                            Uid: "SettingsPageNetworkCellular",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "Cellular",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsBackup",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Backup_ToggleCallHistoryBackup",
                            Uid: "SystemSettings_Calls_Backup_ToggleCallHistoryBackup"
                        ),
                        new(
                            "SystemSettings_Calls_Backup_ToggleCallHistoryBackup_Description",
                            Uid: "SystemSettings_Calls_Backup_ToggleCallHistoryBackup_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false,
                            Under: "ToggleCallHistoryBackup"
                        ),
                        new(
                            "SystemSettings_Calls_Backup_ToggleCallFavoritesBackup",
                            Uid: "SystemSettings_Calls_Backup_ToggleCallFavoritesBackup"
                        ),
                        new(
                            "SystemSettings_Calls_Backup_ToggleCallFavoritesBackup_Description",
                            Uid: "SystemSettings_Calls_Backup_ToggleCallFavoritesBackup_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false,
                            Under: "ToggleCallFavoritesBackup"
                        ),
                        new(
                            "SystemSettings_Calls_Backup_ToggleSyncSettings_Description",
                            Uid: "SystemSettings_Calls_Backup_ToggleSyncSettings_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsAdvanced",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Advanced_LaunchAdvanced",
                            Uid: "SettingsPageCallsAdvanced",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "PhoneAdvanced1",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.All,
                    [new(ExtensionApps, Template: "SettingsExtensionAppListTemplate")]
                ),
            ],
            ["ms-settings:phone", "ms-settings:phone-defaultapps"],
            273
        ),
        new(
            "PhoneSim1",
            null,
            [
                new(
                    "SettingsGroupCallsMyPhoneNumber",
                    Collapse.All,
                    [new("SystemSettings_Calls_DisplayPhoneNumber_Sim1")]
                ),
                new(
                    "SettingsGroupCallsVoicemail",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Voicemail_ToggleDefaultNumber_Sim1",
                            Uid: "SystemSettings_Calls_Voicemail_ToggleDefaultNumber",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_EditVoicemailNumber_Sim1",
                            Uid: "SystemSettings_Calls_Voicemail_EditVoicemailNumber",
                            Template: "CallsNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_VoicemailError_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "Voicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_ToggleVisualVoicemail_Sim1",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            OwnSetting.VoicemailSetup + "_Sim1",
                            Template: "VoicemailSetupTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_CallVoicemail_Sim1",
                            Uid: "SystemSettings_Calls_Voicemail_CallVoicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_VisualVoicemailError_Sim1",
                            Template: "DisplayStringNoConverterSettingTemplate",
                            Under: "VisualVoicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_DualSimVvm_HelperText",
                            Uid: "SystemSettings_Calls_Voicemail_DualSimVvm_HelperText",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsCalls",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Sim1",
                            Uid: "SystemSettings_Calls_Calls_CallerIdPicker",
                            Template: "CallsListTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Status_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallerIdPicker"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Error_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallerIdPicker"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleCallForwarding_Sim1",
                            Uid: "SystemSettings_Calls_Calls_ToggleCallForwarding",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_EditCallForwardingNumber_Sim1",
                            Uid: "SystemSettings_Calls_Calls_EditCallForwardingNumber",
                            Template: "CallsNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingStatus_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallForwarding"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingError_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallForwarding"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingTryAgain_Sim1",
                            Template: "CallsActionSettingTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsLTEVideo",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Sim1",
                            Template: "CallsLTEVideoToggleTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Description_Sim1",
                            Under: "ToggleLTEVideoCalling"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Error_Sim1",
                            Template: "CallsDisplayStringTemplate",
                            Under: "ToggleLTEVideoCalling"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsVideoCapability",
                    Collapse.First,
                    [
                        new("SystemSettings_Calls_Calls_ToggleVideoCapability_Sim1"),
                        new(
                            "SystemSettings_Calls_Calls_ToggleVideoCapability_Description_Sim1",
                            Under: "ToggleVideoCapability"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsSim",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_SIM_LaunchCellularSettings",
                            Uid: "SettingsPageNetworkCellular",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "Cellular",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsAdvanced",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Advanced_LaunchAdvanced",
                            Uid: "SettingsPageCallsAdvanced",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "PhoneAdvanced1",
                            HandlerRequired: false
                        ),
                    ]
                ),
            ]
        ),
        new(
            "PhoneSim2",
            null,
            [
                new(
                    "SettingsGroupCallsMyPhoneNumber",
                    Collapse.All,
                    [new("SystemSettings_Calls_DisplayPhoneNumber_Sim2")]
                ),
                new(
                    "SettingsGroupCallsVoicemail",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Voicemail_ToggleDefaultNumber_Sim2",
                            Uid: "SystemSettings_Calls_Voicemail_ToggleDefaultNumber",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_EditVoicemailNumber_Sim2",
                            Uid: "SystemSettings_Calls_Voicemail_EditVoicemailNumber",
                            Template: "CallsNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_VoicemailError_Sim2",
                            Template: "CallsDisplayStringTemplate",
                            Under: "Voicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_ToggleVisualVoicemail_Sim2",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            OwnSetting.VoicemailSetup + "_Sim2",
                            Template: "VoicemailSetupTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_CallVoicemail_Sim2",
                            Uid: "SystemSettings_Calls_Voicemail_CallVoicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_VisualVoicemailError_Sim2",
                            Template: "DisplayStringNoConverterSettingTemplate",
                            Under: "VisualVoicemail"
                        ),
                        new(
                            "SystemSettings_Calls_Voicemail_DualSimVvm_HelperText",
                            Uid: "SystemSettings_Calls_Voicemail_DualSimVvm_HelperText",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsCalls",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Sim2",
                            Uid: "SystemSettings_Calls_Calls_CallerIdPicker",
                            Template: "CallsListTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Status_Sim2",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallerIdPicker"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallerIdPicker_Error_Sim2",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallerIdPicker"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleCallForwarding_Sim2",
                            Uid: "SystemSettings_Calls_Calls_ToggleCallForwarding",
                            Template: "BooleanSettingWithProgressTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_EditCallForwardingNumber_Sim2",
                            Uid: "SystemSettings_Calls_Calls_EditCallForwardingNumber",
                            Template: "CallsNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingStatus_Sim2",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallForwarding"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingError_Sim2",
                            Template: "CallsDisplayStringTemplate",
                            Under: "CallForwarding"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_CallForwardingTryAgain_Sim2",
                            Template: "CallsActionSettingTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsLTEVideo",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Sim2",
                            Template: "CallsLTEVideoToggleTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Description_Sim2",
                            Under: "ToggleLTEVideoCalling"
                        ),
                        new(
                            "SystemSettings_Calls_Calls_ToggleLTEVideoCalling_Error_Sim2",
                            Template: "CallsDisplayStringTemplate",
                            Under: "ToggleLTEVideoCalling"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsVideoCapability",
                    Collapse.First,
                    [
                        new("SystemSettings_Calls_Calls_ToggleVideoCapability_Sim2"),
                        new(
                            "SystemSettings_Calls_Calls_ToggleVideoCapability_Description_Sim2",
                            Under: "ToggleVideoCapability"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsSim",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_SIM_LaunchCellularSettings",
                            Uid: "SettingsPageNetworkCellular",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "Cellular",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsAdvanced",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_Advanced_LaunchAdvanced",
                            Uid: "SettingsPageCallsAdvanced",
                            Template: "HyperLinkLaunchAsFlowSettingTemplate",
                            Page: "PhoneAdvanced2",
                            HandlerRequired: false
                        ),
                    ]
                ),
            ]
        ),
        new(
            "PhoneAdvanced1",
            "SettingsPageCallsAdvanced/DisplayName",
            [
                new(
                    "SettingsGroupCallsCallTransfer",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_CallTransfer_Toggle_Discription",
                            Uid: "SystemSettings_Calls_CallTransfer_Toggle_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                        new(
                            "SystemSettings_Calls_CallTransfer_Toggle_Sim1",
                            Uid: "SystemSettings_Calls_CallTransfer_Toggle"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "PhoneAdvanced2",
            "SettingsPageCallsAdvanced/DisplayName",
            [
                new(
                    "SettingsGroupCallsCallTransfer",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_CallTransfer_Toggle_Discription",
                            Uid: "SystemSettings_Calls_CallTransfer_Toggle_Description",
                            Template: "DisplayStringSettingTemplate",
                            HandlerRequired: false
                        ),
                        new(
                            "SystemSettings_Calls_CallTransfer_Toggle_Sim2",
                            Uid: "SystemSettings_Calls_CallTransfer_Toggle"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "TextReply",
            null,
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_TextReply_Options",
                            Uid: "SystemSettings_Calls_TextReply_Options",
                            Template: "CallsTextReplyCollectionTemplate"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "PhoneDefaultApps",
            null,
            [
                new(
                    "SettingsGroupCallsDefaultAppsCallingAndMessaging",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_DefaultApps_SpamFilterPicker",
                            Uid: "SystemSettings_Calls_DefaultApps_SpamFilterPicker",
                            Template: "MinWidth280ListSettingComboBoxTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCallsDefaultAppsCalling",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_DefaultApps_CallerIdPicker",
                            Uid: "SystemSettings_Calls_DefaultApps_CallerIdPicker",
                            Template: "MinWidth280ListSettingComboBoxTemplate"
                        ),
                        new(
                            "SystemSettings_Calls_Other_VideoUpgradePicker",
                            Uid: "SystemSettings_Calls_Other_VideoUpgradePicker",
                            Template: "MinWidth280ListSettingComboBoxTemplate"
                        ),
                        new(
                            OwnSetting.RecordingApplication,
                            Uid: "SystemSettings_Calls_Other_RecordingApplicationPicker",
                            Template: "MinWidth280ListSettingComboBoxTemplate"
                        ),
                        new(
                            OwnSetting.RecordingNotice,
                            Uid: "PhoneSettings_RecordingNotAvailable"
                        ),
                    ]
                ),
            ],
            ["ms-settings:phone-defaultapps"]
        ),
        new(
            "AudioRouting",
            "SettingsPageCallsAudioRouting/DisplayName",
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Calls_AudioRouting_Picker",
                            Uid: "SystemSettings_Calls_AudioRouting_Picker",
                            Template: "CallsListTemplateWithoutProgress"
                        ),
                        new(
                            "SystemSettings_Calls_AudioRouting_Toggle",
                            Uid: "SystemSettings_Calls_AudioRouting_Toggle"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "Messaging",
            "SettingsPageMessaging/DisplayName",
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_Enterprise_ControlledDescription",
                            Uid: "SystemSettings_Messaging_Enterprise_ControlledDescription",
                            Template: "MessagingEnterpriseControlledTemplate",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingTextBackup",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_CloudMessage1",
                            Uid: "SystemSettings_Messaging_CloudMessage1"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingSmsMms",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_SmsDeliveryNotify1",
                            Uid: "SystemSettings_Messaging_SmsDeliveryNotify1"
                        ),
                        new(
                            "SystemSettings_Messaging_MmsDeliveryNotify1",
                            Uid: "SystemSettings_Messaging_MmsDeliveryNotify1"
                        ),
                        new(
                            "SystemSettings_Messaging_MmsAcknowledgement1",
                            Uid: "SystemSettings_Messaging_MmsAcknowledgement1"
                        ),
                        new(
                            "SystemSettings_Messaging_AllowMmsIfDataIsOff1",
                            Uid: "SystemSettings_Messaging_AllowMmsIfDataIsOff1"
                        ),
                        new(
                            "SystemSettings_Messaging_AllowMmsIfDataIsOffWhileRoaming1",
                            Uid: "SystemSettings_Messaging_AllowMmsIfDataIsOffWhileRoaming1"
                        ),
                        new(
                            "SystemSettings_Messaging_GroupText1",
                            Uid: "SystemSettings_Messaging_GroupText1"
                        ),
                        new(
                            "SystemSettings_Messaging_AutoDownload1",
                            Uid: "SystemSettings_Messaging_AutoDownload1"
                        ),
                        new(
                            "SystemSettings_Messaging_EmergencyAlertsNavigation",
                            Uid: "SystemSettings_Messaging_EmergencyAlertsNavigation",
                            Template: "MessagingNavigationTemplate",
                            Page: "EmergencyAlerts"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingRcs",
                    Collapse.All,
                    [
                        new(OwnSetting.ChatNotice, Uid: "PhoneSettings_ChatNotAvailable"),
                        new(
                            "SystemSettings_Messaging_RcsEnabled1",
                            Uid: "SystemSettings_Messaging_RcsEnabled1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsSendReadReceipt1",
                            Uid: "SystemSettings_Messaging_RcsSendReadReceipt1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsFileTransferAutoAccept1",
                            Uid: "SystemSettings_Messaging_RcsFileTransferAutoAccept1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsFileTransferAutoAcceptWhileRoaming1",
                            Uid: "SystemSettings_Messaging_RcsFileTransferAutoAcceptWhileRoaming1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsIdentity1",
                            Uid: "SystemSettings_Messaging_RcsIdentity1",
                            Template: "MessagingNumberValueTemplate"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsIdentityDescription1",
                            Uid: "SystemSettings_Messaging_RcsIdentityDescription1",
                            Under: "RcsIdentity1"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingSim",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_Sim1Navigation",
                            Uid: "SystemSettings_Messaging_Sim1Navigation",
                            Template: "MessagingNavigationTemplate",
                            Page: "MessagingSim1"
                        ),
                        new(
                            "SystemSettings_Messaging_Sim2Navigation",
                            Uid: "SystemSettings_Messaging_Sim2Navigation",
                            Template: "MessagingNavigationTemplate",
                            Page: "MessagingSim2"
                        ),
                        new(
                            "SystemSettings_Messaging_CellularSimNavigation",
                            Uid: "SystemSettings_Messaging_CellularSimNavigation",
                            Template: "MessagingNavigationTemplate",
                            Page: "Cellular",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingDefaultApps",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_DefaultAppSelection",
                            Uid: "SystemSettings_Messaging_DefaultAppSelection",
                            Template: "MessagingDefaultAppSelectionTemplate"
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.All,
                    [new(ExtensionApps, Template: "SettingsExtensionAppListTemplate")]
                ),
            ],
            ["ms-settings:messaging"],
            274
        ),
        new(
            "MessagingSim1",
            null,
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_Enterprise_ControlledDescription",
                            Uid: "SystemSettings_Messaging_Enterprise_ControlledDescription",
                            Template: "MessagingEnterpriseControlledTemplate",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingSmsMms",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_CloudMessage1",
                            Uid: "SystemSettings_Messaging_CloudMessage1"
                        ),
                        new(
                            "SystemSettings_Messaging_SmsDeliveryNotify1",
                            Uid: "SystemSettings_Messaging_SmsDeliveryNotify1"
                        ),
                        new(
                            "SystemSettings_Messaging_MmsDeliveryNotify1",
                            Uid: "SystemSettings_Messaging_MmsDeliveryNotify1"
                        ),
                        new(
                            "SystemSettings_Messaging_MmsAcknowledgement1",
                            Uid: "SystemSettings_Messaging_MmsAcknowledgement1"
                        ),
                        new(
                            "SystemSettings_Messaging_AllowMmsIfDataIsOff1",
                            Uid: "SystemSettings_Messaging_AllowMmsIfDataIsOff1"
                        ),
                        new(
                            "SystemSettings_Messaging_AllowMmsIfDataIsOffWhileRoaming1",
                            Uid: "SystemSettings_Messaging_AllowMmsIfDataIsOffWhileRoaming1"
                        ),
                        new(
                            "SystemSettings_Messaging_GroupText1",
                            Uid: "SystemSettings_Messaging_GroupText1"
                        ),
                        new(
                            "SystemSettings_Messaging_AutoDownload1",
                            Uid: "SystemSettings_Messaging_AutoDownload1"
                        ),
                        new(
                            "SystemSettings_Messaging_SmsCenterNumber1",
                            Uid: "SystemSettings_Messaging_SmsCenterNumber1"
                        ),
                        new(
                            "SystemSettings_Messaging_EmergencyAlertsNavigation",
                            Uid: "SystemSettings_Messaging_EmergencyAlertsNavigation",
                            Template: "MessagingNavigationTemplate",
                            Page: "EmergencyAlerts"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingRcs",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_RcsEnabled1",
                            Uid: "SystemSettings_Messaging_RcsEnabled1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsSendReadReceipt1",
                            Uid: "SystemSettings_Messaging_RcsSendReadReceipt1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsFileTransferAutoAccept1",
                            Uid: "SystemSettings_Messaging_RcsFileTransferAutoAccept1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsFileTransferAutoAcceptWhileRoaming1",
                            Uid: "SystemSettings_Messaging_RcsFileTransferAutoAcceptWhileRoaming1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsIdentity1",
                            Uid: "SystemSettings_Messaging_RcsIdentity1"
                        ),
                        new(
                            "SystemSettings_Messaging_RcsIdentityDescription1",
                            Uid: "SystemSettings_Messaging_RcsIdentityDescription1",
                            Under: "RcsIdentity1"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "MessagingSim2",
            null,
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_Enterprise_ControlledDescription",
                            Uid: "SystemSettings_Messaging_Enterprise_ControlledDescription",
                            Template: "MessagingEnterpriseControlledTemplate",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMessagingSmsMms",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_CloudMessage2",
                            Uid: "SystemSettings_Messaging_CloudMessage2"
                        ),
                        new(
                            "SystemSettings_Messaging_SmsDeliveryNotify2",
                            Uid: "SystemSettings_Messaging_SmsDeliveryNotify2"
                        ),
                        new(
                            "SystemSettings_Messaging_MmsDeliveryNotify2",
                            Uid: "SystemSettings_Messaging_MmsDeliveryNotify2"
                        ),
                        new(
                            "SystemSettings_Messaging_MmsAcknowledgement2",
                            Uid: "SystemSettings_Messaging_MmsAcknowledgement2"
                        ),
                        new(
                            "SystemSettings_Messaging_AllowMmsIfDataIsOff2",
                            Uid: "SystemSettings_Messaging_AllowMmsIfDataIsOff2"
                        ),
                        new(
                            "SystemSettings_Messaging_AllowMmsIfDataIsOffWhileRoaming2",
                            Uid: "SystemSettings_Messaging_AllowMmsIfDataIsOffWhileRoaming2"
                        ),
                        new(
                            "SystemSettings_Messaging_GroupText2",
                            Uid: "SystemSettings_Messaging_GroupText2"
                        ),
                        new(
                            "SystemSettings_Messaging_AutoDownload2",
                            Uid: "SystemSettings_Messaging_AutoDownload2"
                        ),
                        new(
                            "SystemSettings_Messaging_SmsCenterNumber2",
                            Uid: "SystemSettings_Messaging_SmsCenterNumber2"
                        ),
                        new(
                            "SystemSettings_Messaging_EmergencyAlertsNavigation",
                            Uid: "SystemSettings_Messaging_EmergencyAlertsNavigation",
                            Template: "MessagingNavigationTemplate",
                            Page: "EmergencyAlerts"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "EmergencyAlerts",
            null,
            [
                new(
                    "SettingsGroupMessagingEmergencyAlerts",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Messaging_SpanishLanguageAlert",
                            Uid: "SystemSettings_Messaging_SpanishLanguageAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_ExtremeAlert",
                            Uid: "SystemSettings_Messaging_ExtremeAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_SevereAlert",
                            Uid: "SystemSettings_Messaging_SevereAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_AmberAlert",
                            Uid: "SystemSettings_Messaging_AmberAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_RequiredMonthlyTest",
                            Uid: "SystemSettings_Messaging_RequiredMonthlyTest"
                        ),
                        new(
                            "SystemSettings_Messaging_PresidentialAlert",
                            Uid: "SystemSettings_Messaging_PresidentialAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_NlAlert",
                            Uid: "SystemSettings_Messaging_NlAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_EtwsAlert",
                            Uid: "SystemSettings_Messaging_EtwsAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_TaiwanPresidentialAlert",
                            Uid: "SystemSettings_Messaging_TaiwanPresidentialAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_TaiwanEmergencyAlert",
                            Uid: "SystemSettings_Messaging_TaiwanEmergencyAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_TaiwanAlert",
                            Uid: "SystemSettings_Messaging_TaiwanAlert"
                        ),
                        new(
                            "SystemSettings_Messaging_TaiwanRequiredMonthlyTestAlert",
                            Uid: "SystemSettings_Messaging_TaiwanRequiredMonthlyTestAlert"
                        ),
                    ]
                ),
            ]
        ),
        // Only the lines about the phone. Windows has the rest of this page itself.
        new(
            "About",
            "SettingsPageAbout/DisplayName",
            [
                new(
                    "SettingsGroupPCSystemDeviceDetails",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_PCSystem_MobileOperatorDisplayName",
                            Uid: "SystemSettings_PCSystem_MobileOperatorDisplayName",
                            Template: "LabeledStringTemplate"
                        ),
                        new(
                            "SystemSettings_PCSystem_Imei",
                            Uid: "SystemSettings_PCSystem_Imei",
                            Template: "LabeledStringTemplate"
                        ),
                        new(
                            "SystemSettings_PCSystem_Ims",
                            Uid: "SystemSettings_PCSystem_Ims",
                            Template: "LabeledStringTemplate"
                        ),
                        new(
                            "SystemSettings_PCSystem_Imsi",
                            Uid: "SystemSettings_PCSystem_Imsi",
                            Template: "LabeledStringTemplate"
                        ),
                        new(
                            "SystemSettings_PCSystem_MsIsdn",
                            Uid: "SystemSettings_PCSystem_MsIsdn",
                            Template: "LabeledStringTemplate"
                        ),
                    ]
                ),
            ],
            ["ms-settings:about"]
        ),
        new(
            "Cellular",
            "SettingsPageNetworkCellular/DisplayName",
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Mobile_Cellular_Connections",
                            Template: "CellularListTemplate"
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_DataUsage_WifiFailOver",
                            Template: "WiFiFailOver",
                            Address: "ms-settings:network-status"
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_LearnMore",
                            Uid: "SystemSettings_Connections_MobileBroadband_LearnMore",
                            Template: "UriLinkSettingTemplate",
                            Address: "https://go.microsoft.com/fwlink/?linkid=874515",
                            HandlerRequired: false
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.All,
                    [new(ExtensionApps, Template: "SettingsExtensionAppListTemplate")]
                ),
            ],
            ["ms-settings:network-cellular"],
            99
        ),
        new(
            "CellularSim",
            null,
            [
                new(
                    "SettingsGroupCellularSimInfo",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_SubscriberNumberDisplay",
                            Template: "MobileBroadbandSubscriberNumberSettingTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_SimNameDisplay",
                            Template: "SimNameTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_LaunchSTKUX",
                            Template: "MobileBroadbandGeneralActionSettingTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupCellularNetwork",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ModeSelection",
                            Template: "MobileBroadbandComboxTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_ModeSelectionLabel",
                            Template: "MobileBroadbandLabelTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_DataSpeedSelection",
                            Template: "DataSpeedComboxTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_NetworkTypeSelection",
                            Template: "MobileBroadbandComboxTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_NetworkSelection",
                            Template: "MobileBroadbandNetworkSelectionTemplate",
                            Dialog: "MobileBroadbandManualNetworkSelectionDialogTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_ActiveNetworkDisplay",
                            Template: "MobileBroadbandActiveNetworkTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_AvoidCurrentCDMANetwork",
                            Template: "MobileBroadbandGeneralActionWithLabelSettingTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMobileOperator",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_SprintHFA",
                            Template: "MobileBroadbandGeneralActionSettingTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_ConnectionProfileSelection",
                            Template: "NetworkProfileComboxTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_UpdateSettings",
                            Template: "MobileBroadbandUpdateOperatorSettingTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsSIMContacts",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_Sim_Import_Contacts",
                            Template: "SimImportContactsSettingTemplate",
                            Dialog: "SimImportContactsDialogTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMeteredConnection",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_SetMeteredConnection",
                            Template: "MeteredToggleTemplate"
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_IMSSettingTitle",
                            Template: "CellularIMSSettingsTitleTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_IMSVoLTEToggle",
                            Template: "MobileBroadbandIMSVoLTESettingTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_IMSRoaming",
                            Template: "MobileBroadbandRoamingTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_IMSRegistration",
                            Template: "MobileBroadbandIMSRegistrationSettingTemplate"
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_WiFiCallingPreference",
                            Template: "MobileBroadbandWiFiCallingPreferenceSettingTemplate",
                            Dialog: "MobileBroadbandWiFiCallingDialogTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupAPNProvisioning",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_DefaultAPNSelection",
                            Template: "DefaultAPNComboxTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_InternetAPN",
                            Template: "AddAPNUseSettingDataBaseTemplate",
                            Page: "Apn"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupInternetAPN",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_InternetAPN_Collection",
                            Uid: "SystemSettings_Connections_MobileBroadband_InternetAPN_Collection",
                            Template: "APNListTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupLTEAttachAPN",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_LTEAttachAPN",
                            Template: "MobileBroadbandLTEAttachInfoTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_LTEAttachAPN_Collection",
                            Template: "APNListTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMMSAPN",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_MMSAPN",
                            Template: "AddAPNUseSettingDataBaseTemplate",
                            Page: "Apn"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_MMSAPN_Collection",
                            Uid: "SystemSettings_Connections_MobileBroadband_MMSAPN_Collection",
                            Template: "APNListTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupPLMN",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_PLMN",
                            Template: "AddAPNUseSettingDataBaseTemplate",
                            Page: "Plmn"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_PLMN_Collection",
                            Template: "PLMNListTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsPageGroupMobileProperties",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_AdapterProperty",
                            Template: "NetworkSettingsListWithCopyTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupMBSimPin",
                    Collapse.Flag,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_EnableSimPin1",
                            Template: "MobileBroadbandPinSettingTemplate",
                            Dialog: "EnableSIMPinDialogTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_EditSimPin1",
                            Template: "MobileBroadbandPinSettingTemplate",
                            Dialog: "ChangeSIMPinDialogTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_DisableSimPin1",
                            Template: "MobileBroadbandPinSettingTemplate",
                            Dialog: "DisableSIMPinDialogTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_UnblockSimPin1Error",
                            Template: "MobileBroadbandSimIsDeadSettingTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_UnblockSimPin1",
                            Template: "MobileBroadbandPinSettingTemplate",
                            Dialog: "UnblockSIMPinDialogTemplate"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "Apn",
            null,
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_APNEditor",
                            Template: "MobileBroadbandGenericAPNEditorTemplate",
                            Dialog: "MobileBroadbandAPNEditorDialogTemplate"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "ESim",
            null,
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_Notification",
                            Template: "MobileBroadbandESimNotificationTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupESimProfile",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_AddProfile",
                            Template: "MobileBroadbandESimAddProfileTemplate",
                            Dialog: "MobileBroadbandESimAddProfileDialogTemplate"
                        ),
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_ProfileList",
                            Template: "MobileBroadbandESimProfileListTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupESimAuthentication",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_AuthPreference",
                            Uid: "SystemSettings_Connections_MobileBroadband_ESim_AuthPreference",
                            Template: "MobileBroadbandESimAuthPreference"
                        ),
                    ]
                ),
                new(
                    "SettingsPageGroupESimInfo",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_Information",
                            Template: "MobileBroadbandESimInformation"
                        ),
                    ]
                ),
                new(
                    "SettingsPageGroupESimSMDPAddress",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_SMDPAddress",
                            Template: "MobileBroadbandESimSMDPAddress"
                        ),
                    ]
                ),
                new(
                    "SettingsPageGroupESimMemoryReset",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_ESim_MemoryReset",
                            Template: "ESimMemoryResetDefault",
                            Dialog: "MobileBroadbandESimMemoryResetDialogTemplate"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "WiFiCalling",
            "SettingsPageNetworkWiFiCalling/DisplayName",
            [
                new(
                    "SettingsGroupWiFiCalling",
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_WiFiCalling_Connections",
                            Template: "WiFiCallingTemplate",
                            Dialog: "WiFiCallingDialogTemplate"
                        ),
                    ]
                ),
                new(
                    null,
                    Collapse.All,
                    [new(ExtensionApps, Template: "SettingsExtensionAppListTemplate")]
                ),
            ],
            Feedback: 104
        ),
        new(
            "WiFiCallingConfig",
            null,
            [
                new(
                    "SettingsGroupWiFiCallingConfig_Properties",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_WiFiCallingConfig_Properties",
                            Template: "WiFiCallingConfigPropertiesTemplate",
                            Dialog: "WiFiCallingRemoveConfigDialogTemplate"
                        ),
                    ]
                ),
                new(
                    "SettingsGroupWiFiCallingConfig_FriendlyName",
                    Collapse.First,
                    [
                        new(
                            "SystemSettings_WiFiCallingConfig_FriendlyName",
                            Template: "WiFiCallingConfigFriendlyNameTemplate"
                        ),
                    ]
                ),
            ]
        ),
        new(
            "Plmn",
            null,
            [
                new(
                    null,
                    Collapse.All,
                    [
                        new(
                            "SystemSettings_Connections_MobileBroadband_PLMNEditor",
                            Template: "MobileBroadbandGenericPLMNEditorTemplate",
                            Dialog: "MobileBroadbandSavePLMNDialogTemplate"
                        ),
                    ]
                ),
            ]
        ),
    ];
}
