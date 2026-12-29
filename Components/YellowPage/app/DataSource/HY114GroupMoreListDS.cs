/*++

Module Name:

    HY114GroupMoreListDS.cs

Abstract:

    Prepare the hotline category and city parameters and apply the
    category glyph to each point of interest in the resulting page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;

using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

public class HY114GroupMoreListDS : HY114BaseDS
{
    private readonly string _code2;

    public HY114GroupMoreListDS(string code2, string cityCode, bool useMock = false)
        : base("GroupMoreList", useMock)
    {
        _code2 = code2;

        AddParam("code2", code2);
        AddParam("cityCode", cityCode);
        AddParam("resultCount", _resultCount.ToString(CultureInfo.CurrentCulture));
    }

    protected override Task<IList<object>> LoadMoreItemsOverrideAsync(
        CancellationToken c,
        uint count
    )
    {
        return LoadListAsync(false, list => AddDefaultFontIcon(_code2, list));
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
