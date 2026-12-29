/*++

Module Name:

    HY114GroupDetailDS.cs

Abstract:

    Read the single hotline brand in a GroupDetail result.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Threading.Tasks;
using Windows.Data.Json;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

public partial class HY114GroupDetailDS : HY114BaseDS
{
    public HY114HotLineBrand? Brand { get; set; }

    public async Task<bool> LoadRemoteData(string? id)
    {
        if (GetResponse is not { } request)
        {
            return false;
        }

        var parameters = new Dictionary<string, string?> { ["id"] = id };
        string? jsonStr = await request("GroupDetail", parameters);
        JsonObject? jObj = EnsureSuccessStatusCode(jsonStr, out _errorCode);

        if (jObj == null || _errorCode != ErrorCodeKeys.Success)
        {
            return false;
        }

        //
        // A successful response need not contain exactly one record.
        // Leave that distinction visible to the caller.
        //

        Brand = ParseJsonString(jObj);
        return true;
    }

    private HY114HotLineBrand? ParseJsonString(JsonObject jObj)
    {
        JsonArray data = jObj.GetNamedArray("data");

        if (data.Count != 1)
        {
            return null;
        }

        return HY114HotLineBrand.FromJson(data[0].GetObject());
    }
}
