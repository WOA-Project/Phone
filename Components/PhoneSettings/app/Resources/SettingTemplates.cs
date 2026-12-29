/*++

Module Name:

    SettingTemplates.cs

Abstract:

    Finds the template for a setting.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.Storage.Streams;

namespace CallsSettingsApp;

/// <summary>The template that a page names for a setting, or the one for its type.</summary>
internal static class SettingTemplates
{
    public static DataTemplate? Find(SettingNode setting)
    {
        // A number alone looks lost between the cards of Windows 11.
        if (
            Appearance.IsWindows11
            && setting.Entry.Id.StartsWith("SystemSettings_Calls_DisplayPhoneNumber")
        )
        {
            return Application.Current.Resources["PhoneNumberTemplate"] as DataTemplate;
        }
        string name = setting.Entry.Template
            ?? setting.Type switch
            {
                SettingType.Boolean => "BooleanSettingTemplate",
                SettingType.String or SettingType.LabeledString => "StringSettingTemplate",
                SettingType.List => "MinWidth280ListSettingComboBoxTemplate",
                SettingType.Action => "ActionSettingTemplate",
                SettingType.Collection => "CallsTextReplyCollectionTemplate",
                _ => "DisplayStringSettingTemplate",
            };
        return Application.Current.Resources[name] as DataTemplate;
    }
}
