/*++

Module Name:

    WindowsAssets.cs

Abstract:

    The coloured icons and the account picture of this installation of Windows.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Media.Imaging;
using Windows.ApplicationModel.Resources.Core;
using Windows.Storage;
using Windows.System;

namespace PhoneSettings;

/// <summary>What the pane of the Windows 11 Settings app shows and only this PC has: its coloured icons and the user. Everything can be missing.</summary>
internal static class WindowsAssets
{
    private const string SettingsApp = "Windows.UI.SettingsAppThreshold";
    private static Task? loading;

    /// <summary>An icon of the pane, out of the resources of the installed Settings app.</summary>
    public static async Task<ImageSource?> IconAsync(string name)
    {
        try
        {
            if (new Windows.UI.ViewManagement.AccessibilitySettings().HighContrast)
            {
                return null;
            }
            await (loading ??= LoadAsync());
            if (
                !ResourceManager.Current.AllResourceMaps.TryGetValue(
                    SettingsApp,
                    out ResourceMap? icons
                )
                || !icons.TryGetValue(
                    $"Files/SystemSettings/Assets/Icons/ContrastStandard/{name}.png",
                    out NamedResource? icon
                )
            )
            {
                return null;
            }
            var image = new BitmapImage();
            await image.SetSourceAsync(await icon.Resolve().GetValueAsStreamAsync());
            return image;
        }
        catch (Exception e)
            when (e
                    is COMException
                        or IOException
                        or UnauthorizedAccessException
                        or ArgumentException
            )
        {
            return null;
        }
    }

    private static async Task LoadAsync()
    {
        string file = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.Windows),
            $@"SystemResources\{SettingsApp}\{SettingsApp}.pri"
        );
        if (File.Exists(file))
        {
            ResourceManager.Current.LoadPriFiles([await CopyAsync(file)]);
        }
    }

    /// <summary>An app may read files of Windows, but only gets a StorageFile for a copy of its own. That stays until Windows has a new one.</summary>
    private static async Task<StorageFile> CopyAsync(string file)
    {
        string copy = Path.Combine(
            ApplicationData.Current.LocalCacheFolder.Path,
            Path.GetFileName(file)
        );
        var original = new FileInfo(file);
        var last = new FileInfo(copy);
        if (
            !last.Exists
            || last.Length != original.Length
            || last.LastWriteTimeUtc != original.LastWriteTimeUtc
        )
        {
            await Task.Run(() => File.Copy(file, copy, true)); // keeps the date
        }
        return await StorageFile.GetFileFromPathAsync(copy);
    }

    /// <summary>A text of the WinUI controls, in the language of Windows.</summary>
    public static string ControlText(string name) =>
        ResourceManager
            .Current.AllResourceMaps.Values.Select(map =>
                map.TryGetValue("Microsoft.UI.Xaml/Resources/" + name, out NamedResource? text)
                    ? text.Resolve().ValueAsString
                    : null
            )
            .FirstOrDefault(text => text != null)
        ?? "";

    /// <summary>The name, the address and the picture of the user, as far as the privacy settings of Windows let an app see them.</summary>
    public static async Task<(string Name, string Address, ImageSource? Picture)> UserAsync()
    {
        string name = Environment.UserName,
            address = "";
        try
        {
            IReadOnlyList<User> users = await User.FindAllAsync();
            if (users.Count == 0)
            {
                return (name, address, null);
            }
            async Task<string> Get(string property) =>
                await users[0].GetPropertyAsync(property) as string ?? "";
            string full = await Get(KnownUserProperties.DisplayName);
            name = full.Length != 0 ? full : name;
            address = await Get(KnownUserProperties.AccountName);
            if (
                await users[0].GetPictureAsync(UserPictureSize.Size208x208) is not { } file
            )
            {
                return (name, address, null);
            }
            var image = new BitmapImage();
            await image.SetSourceAsync(await file.OpenReadAsync());
            return (name, address, image);
        }
        catch (Exception e) when (e is COMException or IOException or UnauthorizedAccessException)
        {
            return (name, address, null);
        }
    }
}
