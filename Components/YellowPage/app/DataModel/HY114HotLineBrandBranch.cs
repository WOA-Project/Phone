/*++

Module Name:

    HY114HotLineBrandBranch.cs

Abstract:

    Read the branch detail record from a GroupCustDetail response.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public class HY114HotLineBrandBranch
{
    public HY114BasicInfo BasicInfo { get; set; } = null!;
    public HY114LevelInfo LevelInfo { get; set; } = null!;
    public HY114GeoInfo GeoInfo { get; set; } = null!;
    public HY114OtherInfo OtherInfo { get; set; } = null!;

    public static HY114HotLineBrandBranch FromJson(JsonObject jObj)
    {
        return new HY114HotLineBrandBranch
        {
            BasicInfo = HY114BasicInfo.FromJson(jObj),
            GeoInfo = HY114GeoInfo.FromJson(jObj),
            LevelInfo = HY114LevelInfo.FromJson(jObj),
            OtherInfo = HY114OtherInfo.FromJson(jObj)
        };
    }
}
