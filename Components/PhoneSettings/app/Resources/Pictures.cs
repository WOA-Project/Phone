/*++

Module Name:

    Pictures.cs

Abstract:

    Loads the pictures that settings give out.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.Storage.Streams;

namespace CallsSettingsApp;

/// <summary>Pictures come from the settings as a file name, as the bytes of a file or as a stream.</summary>
internal static class Pictures
{
    public static BitmapImage? Load(object? value)
    {
        if (value is string name)
        {
            return name.Length != 0 && Uri.TryCreate(name, UriKind.Absolute, out Uri? address)
                ? new BitmapImage(address)
                : null;
        }
        if (value is byte[] bytes)
        {
            value = new MemoryStream(bytes).AsRandomAccessStream();
        }
        if (value is not IRandomAccessStream stream)
        {
            return null;
        }
        var picture = new BitmapImage();
        stream.Seek(0);
        _ = SetAsync(picture, stream);
        return picture;
    }

    private static async Task SetAsync(BitmapImage picture, IRandomAccessStream stream)
    {
        try
        {
            await picture.SetSourceAsync(stream);
        }
        catch (Exception) { } // not a picture: the place stays empty
    }
}
