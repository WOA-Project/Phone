/*++

Module Name:

    HY114ClassforCustListDS.cs

Abstract:

    Prepare a nearby category request and apply the category glyph
    to each point of interest in the resulting page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;

using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

public class HY114ClassforCustListDS : HY114BaseDS
{
    private readonly string _classcode2;

    public HY114ClassforCustListDS(string classcode2, bool useMock = false)
        : base("ClassforCustList", useMock)
    {
        _classcode2 = classcode2;

        AddParam("classcode2", classcode2);
        AddParam("resultCount", _resultCount.ToString(CultureInfo.CurrentCulture));
        AddLocationParams();
    }

    protected override Task<IList<object>> LoadMoreItemsOverrideAsync(
        CancellationToken c,
        uint count
    )
    {
        return LoadListAsync(true, list => AddDefaultFontIcon(_classcode2, list));
    }

    private void AddDefaultFontIcon(string code, List<HY114NearbyPOI> list)
    {
        string glyph = LocalCategoryDS.GetGlyphValue(code);

        foreach (HY114NearbyPOI poi in list)
        {
            poi.BasicInfo.GlyphValue = glyph;
        }
    }
}
