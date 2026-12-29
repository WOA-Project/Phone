/*++

Module Name:

    HY114T9SearchDS.cs

Abstract:

    Assemble a numeric Nearby Numbers search. The original T9 service
    uses a text result count and an integer sort order.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;

namespace YellowPageUAP.DataSource;

public class HY114T9SearchDS : HY114BaseDS
{
    public HY114T9SearchDS(string t9number, int sortBy, bool useMock = false)
        : base("T9Search", useMock)
    {
        AddParam("T9number", t9number);
        AddParam("sortBy", sortBy);
        AddParam("resultCount", _resultCount.ToString(CultureInfo.CurrentCulture));
        AddLocationParams();
    }

    protected override Task<IList<object>> LoadMoreItemsOverrideAsync(
        CancellationToken c,
        uint count
    )
    {
        return LoadListAsync(true, AddDefaultFontIcon_NearbyPOIList);
    }
}
