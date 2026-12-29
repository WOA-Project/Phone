/*++

Module Name:

    PinHelper.cs

Abstract:

    Create the Nearby Numbers secondary tile, render the original logo
    control into its local PNG and update the square image notification.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;
using System.Linq;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading.Tasks;
using Windows.Data.Xml.Dom;
using Windows.Graphics.Imaging;
using Windows.Storage;
using Windows.UI.Notifications;
using Windows.UI.StartScreen;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Media.Imaging;

namespace YellowPageUAP.Common;

public static class PinHelper
{
    public static async Task PinToStart(
        string tileId,
        PoiDetailPageType pageType,
        string? title,
        string? content,
        string attachedParameter,
        UIElement control
    )
    {
        //
        // RequestCreateAsync's result does not gate the file write or the
        // notification in the original PinToStart state machine.
        //

        await CreateTile(tileId, pageType, title, attachedParameter);

        string fileName = tileId + ".png";
        await SaveIconToPic(fileName, control);

        UpdateContent(tileId, title, content, "ms-appdata:///local/" + fileName);
    }

    private static async Task CreateTile(
        string tileId,
        PoiDetailPageType pageType,
        string? title,
        string attachedParameter
    )
    {
        string parameters = string.Format(
            CultureInfo.CurrentCulture,
            "Type={0}&{1}",
            pageType.ToString(),
            attachedParameter
        );

        var logo = new Uri("ms-appx:///Assets/Square150x150Logo.scale-100.png", UriKind.Absolute);
        var tile = new SecondaryTile(tileId, title!, parameters, logo, TileSize.Square150x150);

        await tile.RequestCreateAsync();
    }

    private static async Task SaveIconToPic(string fileName, UIElement root)
    {
        var bitmap = new RenderTargetBitmap();
        await bitmap.RenderAsync(root);
        byte[] pixels = (await bitmap.GetPixelsAsync()).ToArray();

        StorageFile file = await ApplicationData.Current.LocalFolder.CreateFileAsync(
            fileName,
            CreationCollisionOption.ReplaceExisting
        );

        using var stream = await file.OpenAsync(FileAccessMode.ReadWrite);
        BitmapEncoder encoder = await BitmapEncoder.CreateAsync(BitmapEncoder.PngEncoderId, stream);

        encoder.SetPixelData(
            BitmapPixelFormat.Bgra8,
            BitmapAlphaMode.Straight,
            (uint)bitmap.PixelWidth,
            (uint)bitmap.PixelHeight,
            72.0,
            72.0,
            pixels
        );

        await encoder.FlushAsync();
    }

    private static void UpdateContent(string tileId, string? title, string? content, string imageUrl)
    {
        //
        // The square template uses only the rendered image. The original
        // constructs the notification before setting the image source.
        //

        XmlDocument xml = TileUpdateManager.GetTemplateContent(TileTemplateType.TileSquare150x150Image);
        var notification = new TileNotification(xml);

        var image = (XmlElement)xml.GetElementsByTagName("image")[0];
        image.SetAttribute("src", imageUrl);

        TileUpdateManager.CreateTileUpdaterForSecondaryTile(tileId).Update(notification);
    }

    public static async Task DeleteTileIfExist(string tileId)
    {
        if (SecondaryTile.Exists(tileId))
        {
            var tiles = await SecondaryTile.FindAllAsync();
            SecondaryTile tile = tiles.First(item => item.TileId == tileId);

            await tile.RequestDeleteAsync();
        }
    }
}
