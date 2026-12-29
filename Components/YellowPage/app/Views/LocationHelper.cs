/*++

Module Name:

    LocationHelper.cs

Abstract:

    Retain the last position and administrative city used by Nearby
    Numbers. Selecting another city updates the settings independently
    of the cached position.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;

namespace YellowPageUAP.Location;

public partial class LocationHelper
{
    public static bool IsMatched;
    public static string AdminCode = Settings.Current.AdminCode;
    public static string CityName = Settings.Current.CityName;
    public static double Latitude = Settings.Current.Latitude;
    public static double Longitude = Settings.Current.Longitude;

    private static readonly LocalAdminDS _ds = LocalAdminDS.GetInstance();

    public static void ChangeAdminSetting(string cityName, string adminCode)
    {
        Settings.Current.CityName = cityName;
        Settings.Current.AdminCode = adminCode;
        IsMatched = string.Compare(cityName, CityName, StringComparison.OrdinalIgnoreCase) == 0;
    }
}
