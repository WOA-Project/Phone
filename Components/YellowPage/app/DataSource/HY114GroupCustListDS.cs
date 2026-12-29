/*++

Module Name:

    HY114GroupCustListDS.cs

Abstract:

    Request the branches of a selected hotline group using its original
    identifier, numeric sort order and optional location parameters.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;

namespace YellowPageUAP.DataSource;

public class HY114GroupCustListDS : HY114BaseDS
{
    public HY114GroupCustListDS(string? groupId, int sortBy, bool useMock = false)
        : base("GroupCustList", useMock)
    {
        AddParam("groupId", groupId);
        AddParam("sortBy", sortBy);
        AddParam("resultCount", _resultCount.ToString(CultureInfo.CurrentCulture));
        AddLocationParams();
    }

    protected override Task<IList<object>> LoadMoreItemsOverrideAsync(
        CancellationToken c,
        uint count
    )
    {
        return LoadListAsync(true);
    }
}
