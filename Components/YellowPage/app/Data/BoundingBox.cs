/*++

Module Name:

    BoundingBox.cs

Abstract:

    Read the four coordinate fields in the YellowPage city table.

Environment:

    User mode, .NET 9

--*/

using System.Globalization;

namespace YellowPageUAP.DataModel;

public class BoundingBox
{
    public double SouthLatitude { get; set; }
    public double NorthLatitude { get; set; }
    public double WestLongitude { get; set; }
    public double EastLongitude { get; set; }

    public static BoundingBox? FromArray(string[]? coordinates)
    {
        if (coordinates == null || coordinates.Length != 4)
        {
            return null;
        }

        //
        // The table interleaves latitude and longitude. Double.Parse
        // uses the current culture for each coordinate.
        //

        return new BoundingBox
        {
            SouthLatitude = double.Parse(coordinates[0], CultureInfo.CurrentCulture),
            WestLongitude = double.Parse(coordinates[1], CultureInfo.CurrentCulture),
            NorthLatitude = double.Parse(coordinates[2], CultureInfo.CurrentCulture),
            EastLongitude = double.Parse(coordinates[3], CultureInfo.CurrentCulture),
        };
    }
}
