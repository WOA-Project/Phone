/*++

Module Name:

    Appearance.cs

Abstract:

    Chooses between the look of Windows 11 and that of the original pages.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;

namespace CallsSettingsApp;

/// <summary>
/// The two looks. Windows 11 has the one of its own Settings app, older versions keep the one of the original pages.
/// Pages, settings and texts are the same; only Windows10.xaml or Windows11.xaml and the frame of the window differ.
/// </summary>
internal static class Appearance
{
    public static bool IsWindows11 { get; } =
        App.Options.Look switch
        {
            "10" => false,
            "11" => true,
            _ => Environment.OSVersion.Version.Build >= 22000,
        };

    public static ResourceDictionary Load() =>
        new()
        {
            Source = new Uri(
                IsWindows11
                    ? "ms-appx:///Resources/Windows11.xaml"
                    : "ms-appx:///Resources/Windows10.xaml"
            ),
        };

    public static Style Style(string name) => (Style)Application.Current.Resources[name];
}
