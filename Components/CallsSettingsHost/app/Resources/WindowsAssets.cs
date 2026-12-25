/*++

Module Name:

    WindowsAssets.cs

Abstract:

    The coloured icons and the account picture of this installation of Windows.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Runtime.InteropServices;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.Windows.ApplicationModel.Resources;

namespace CallsSettingsApp;

/// <summary>What the pane of the Windows 11 Settings app shows and only this PC has: its coloured icons and the user. Everything can be missing.</summary>
internal static class WindowsAssets
{
    private static ResourceMap? icons;
    private static bool looked;

    /// <summary>An icon of the pane, out of the resources of the installed Settings app.</summary>
    public static async Task<ImageSource?> IconAsync(string name)
    {
        try
        {
            if (new Windows.UI.ViewManagement.AccessibilitySettings().HighContrast)
            {
                return null;
            }
            if (!looked)
            {
                looked = true;
                string file = Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.Windows),
                    @"SystemResources\Windows.UI.SettingsAppThreshold\Windows.UI.SettingsAppThreshold.pri"
                );
                if (File.Exists(file))
                {
                    icons = new ResourceManager(file).MainResourceMap;
                }
            }
            if (
                icons?.TryGetValue($"Files/SystemSettings/Assets/Icons/ContrastStandard/{name}.png")
                is not { Kind: ResourceCandidateKind.EmbeddedData } icon
            )
            {
                return null;
            }
            return await FromAsync(icon.ValueAsBytes);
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

    public static async Task<ImageSource?> PictureAsync()
    {
        try
        {
            using var key = Microsoft.Win32.Registry.LocalMachine.OpenSubKey(
                @"SOFTWARE\Microsoft\Windows\CurrentVersion\AccountPicture\Users\"
                    + System.Security.Principal.WindowsIdentity.GetCurrent().User
            );
            string? file =
                key?.GetValue("Image192") as string ?? key?.GetValue("Image96") as string;
            return file != null && File.Exists(file)
                ? await FromAsync(await File.ReadAllBytesAsync(file))
                : null;
        }
        catch (Exception e)
            when (e
                    is COMException
                        or IOException
                        or UnauthorizedAccessException
                        or System.Security.SecurityException
            )
        {
            return null;
        }
    }

    /// <summary>The full name of the account, or its short one.</summary>
    public static string UserName()
    {
        string name = Environment.UserName;
        if (NetUserGetInfo(null, name, 10, out nint info) != 0)
        {
            return name;
        }
        string? full = Marshal.PtrToStringUni(Marshal.ReadIntPtr(info, 3 * nint.Size)); // USER_INFO_10: name, comment, comment of the user, full name
        _ = NetApiBufferFree(info);
        return string.IsNullOrEmpty(full) ? name : full;
    }

    /// <summary>The address of the Microsoft account that Windows is signed in with.</summary>
    public static string? UserAddress()
    {
        using var key = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(
            @"Software\Microsoft\IdentityCRL\UserExtendedProperties"
        );
        return key?.GetSubKeyNames() is [string only] ? only : null;
    }

    private static async Task<ImageSource> FromAsync(byte[] bytes)
    {
        // Not disposed: the picture is decoded in the size it is shown in, and that is later.
        var stream = new Windows.Storage.Streams.InMemoryRandomAccessStream();
        await stream.WriteAsync(
            System.Runtime.InteropServices.WindowsRuntime.WindowsRuntimeBufferExtensions.AsBuffer(
                bytes
            )
        );
        stream.Seek(0);
        var image = new BitmapImage();
        await image.SetSourceAsync(stream);
        return image;
    }

    [DllImport("netapi32", CharSet = CharSet.Unicode)]
    private static extern int NetUserGetInfo(string? server, string name, int level, out nint info);

    [DllImport("netapi32")]
    private static extern int NetApiBufferFree(nint buffer);
}
