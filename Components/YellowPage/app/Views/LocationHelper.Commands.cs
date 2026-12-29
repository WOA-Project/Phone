/*++

Module Name:

    LocationHelper.Commands.cs

Abstract:

    Open the location privacy settings requested from the Nearby
    Numbers location selector.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Threading.Tasks;
using Windows.System;

namespace YellowPageUAP.Location;

public partial class LocationHelper
{
    public static async Task LaunchLocationSettingPage()
    {
        await Launcher.LaunchUriAsync(new Uri("ms-settings:privacy-location"));
    }
}
