/*++

Module Name:

    HY114CustDetailsDS.cs

Abstract:

    Assemble the CustDetails request and decode its single nearby
    point of interest from the service response.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Threading.Tasks;
using Windows.Data.Json;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

public partial class HY114CustDetailsDS : HY114BaseDS
{
    public HY114NearbyPOI? POI { get; set; }

    public async Task<bool> LoadRemoteData(string? id)
    {
        if (GetResponse is not { } request)
        {
            return false;
        }

        var parameters = new Dictionary<string, string?> { ["id"] = id };
        string? jsonStr = await request("CustDetails", parameters);
        JsonObject? jObj = EnsureSuccessStatusCode(jsonStr, out string errorCode);

        if (jObj == null || errorCode != ErrorCodeKeys.Success)
        {
            return false;
        }

        //
        // A successful status replaces POI with the parser result even
        // when there was no unique record. A failed status leaves it alone.
        //

        POI = ParseJsonString(jObj);
        return true;
    }

    private HY114NearbyPOI? ParseJsonString(JsonObject jObj)
    {
        JsonArray data = jObj.GetNamedArray("data");

        if (data.Count != 1)
        {
            return null;
        }

        return HY114NearbyPOI.FromJson(data[0].GetObject());
    }
}
