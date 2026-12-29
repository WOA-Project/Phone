/*++

Module Name:

    HY114HotLineBrand.cs

Abstract:

    Read the brand detail record from a GroupDetail response.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public class HY114HotLineBrand
{
    public HY114BasicInfo BasicInfo { get; set; } = null!;
    public HY114LevelInfo LevelInfo { get; set; } = null!;
    public HY114OtherInfo OtherInfo { get; set; } = null!;

    public static HY114HotLineBrand FromJson(JsonObject jObj)
    {
        return new HY114HotLineBrand
        {
            BasicInfo = HY114BasicInfo.FromJson(jObj),
            LevelInfo = HY114LevelInfo.FromJson(jObj),
            OtherInfo = HY114OtherInfo.FromJson(jObj)
        };
    }
}
