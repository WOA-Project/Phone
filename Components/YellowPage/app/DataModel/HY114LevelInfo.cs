/*++

Module Name:

    HY114LevelInfo.cs

Abstract:

    Read the region and the two category levels for a point of interest.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public class HY114LevelInfo
{
    public string? RegionCode { get; set; }
    public string? RegionName { get; set; }
    public string? ClassCode1 { get; set; }
    public string? ClassName1 { get; set; }
    public string? ClassCode2 { get; set; }
    public string? ClassName2 { get; set; }

    public static HY114LevelInfo FromJson(JsonObject jObj)
    {
        return new HY114LevelInfo
        {
            RegionCode = jObj.GetNamedString("regionCode", string.Empty),
            RegionName = jObj.GetNamedString("regionName", string.Empty),
            ClassCode1 = jObj.GetNamedString("classCode1", string.Empty),
            ClassName1 = jObj.GetNamedString("classname1", string.Empty),
            ClassCode2 = jObj.GetNamedString("classCode2", string.Empty),
            ClassName2 = jObj.GetNamedString("classname2", string.Empty)
        };
    }
}
