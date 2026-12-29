/*++

Module Name:

    Utils.cs

Abstract:

    Compute the distance in kilometres between the shifted location
    and a nearby point of interest.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.Devices.Geolocation;

namespace YellowPageUAP.Common;

public static class Utils
{
    public static double CalculateDistance(BasicGeoposition poi1, BasicGeoposition poi2)
    {
        const double Radians = Math.PI / 180.0;
        const double EarthRadius = 6371.0;

        if ((poi1.Latitude == 0.0 && poi1.Longitude == 0.0) ||
            (poi2.Latitude == 0.0 && poi2.Longitude == 0.0))
        {
            return 0.0;
        }

        //
        // Convert each coordinate before subtraction. The original does
        // not use altitude or apply any rounding to the returned distance.
        //

        double latitude1 = poi1.Latitude * Radians;
        double longitude1 = poi1.Longitude * Radians;
        double latitude2 = poi2.Latitude * Radians;
        double longitude2 = poi2.Longitude * Radians;

        double longitude = Math.Sin((longitude1 - longitude2) * 0.5);
        double latitude = Math.Sin((latitude1 - latitude2) * 0.5);
        double a = latitude * latitude +
            Math.Cos(latitude2) * Math.Cos(latitude1) * longitude * longitude;

        return (2.0 * Math.Atan2(Math.Sqrt(a), Math.Sqrt(1.0 - a))) * EarthRadius;
    }
}
