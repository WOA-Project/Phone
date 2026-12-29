/*++

Module Name:

    HY114InfoListDS.cs

Abstract:

    Assemble the keyword query and process the returned nearby points.
    The keyword request omits the optional result count field.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Threading;
using System.Threading.Tasks;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

public class HY114InfoListDS : HY114BaseDS
{
    public ObservableCollection<HY114NearbyPOI>? POIs { get; set; }

    public HY114InfoListDS(string keyword, int sortBy, bool useMock = false)
        : base("InfoList", useMock)
    {
        AddParam("keyword", keyword);
        AddParam("sortBy", sortBy);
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
