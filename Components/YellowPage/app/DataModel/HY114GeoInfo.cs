/*++

Module Name:

    HY114GeoInfo.cs

Abstract:

    Read the coordinate and distance strings from a point of interest.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;
using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public class HY114GeoInfo
{
    public double Latitude { get; set; }
    public double Longitude { get; set; }
    public double Distance { get; set; }

    public static HY114GeoInfo FromJson(JsonObject jObj)
    {
        //
        // The original map passes poiX as latitude and poiY as longitude.
        // Each field is a string parsed in the current culture.
        //

        return new HY114GeoInfo
        {
            Latitude = ParseNumber(jObj.GetNamedString("poiX", "0")),
            Longitude = ParseNumber(jObj.GetNamedString("poiY", "0")),
            Distance = ParseNumber(jObj.GetNamedString("distance", "0"))
        };
    }

    private static double ParseNumber(string text)
    {
        NumberFormatInfo format = NumberFormatInfo.CurrentInfo;
        double value = double.Parse(text, format);

        //
        // .NET Native 1.3 cleared the sign on zero and rejected numeric
        // overflow. It accepted nonfinite symbols by exact comparison
        // after trimming whitespace.
        //

        if (double.IsFinite(value))
        {
            return value == 0 ? 0 : value;
        }

        string symbol = text.Trim();
        if (symbol == format.PositiveInfinitySymbol ||
            symbol == format.NegativeInfinitySymbol ||
            symbol == format.NaNSymbol)
        {
            return value;
        }

        //
        // Retry with symbol recognition disabled to distinguish a
        // malformed symbol from an out-of-range numeric value.
        //

        var numeric = (NumberFormatInfo)format.Clone();
        numeric.PositiveInfinitySymbol = string.Empty;
        numeric.NegativeInfinitySymbol = string.Empty;
        numeric.NaNSymbol = string.Empty;
        _ = double.Parse(text, numeric);

        throw new OverflowException();
    }
}
