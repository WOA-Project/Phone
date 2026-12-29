/*++

Module Name:

    HY114NearbyPOI.cs

Abstract:

    Read one Nearby Numbers point of interest. Each of the three
    component models reads its fields from the same JSON object.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public class HY114NearbyPOI
{
    public HY114BasicInfo BasicInfo { get; set; } = null!;
    public HY114LevelInfo LevelInfo { get; set; } = null!;
    public HY114GeoInfo GeoInfo { get; set; } = null!;

    public static HY114NearbyPOI FromJson(JsonObject jObj)
    {
        return new HY114NearbyPOI
        {
            BasicInfo = HY114BasicInfo.FromJson(jObj),
            GeoInfo = HY114GeoInfo.FromJson(jObj),
            LevelInfo = HY114LevelInfo.FromJson(jObj)
        };
    }

    public override string? ToString() => BasicInfo.Name;
}
