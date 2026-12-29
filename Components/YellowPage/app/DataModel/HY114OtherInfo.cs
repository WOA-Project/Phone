/*++

Module Name:

    HY114OtherInfo.cs

Abstract:

    Read the website and social account fields of a hotline record.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public class HY114OtherInfo
{
    public string? Url { get; set; }
    public string? Weibo { get; set; }
    public string? Weixin { get; set; }
    public string? Yixin { get; set; }

    public static HY114OtherInfo FromJson(JsonObject jObj)
    {
        return new HY114OtherInfo
        {
            Url = jObj.GetNamedString("url", string.Empty),
            Weibo = jObj.GetNamedString("weibo", string.Empty),
            Weixin = jObj.GetNamedString("weixin", string.Empty),
            Yixin = jObj.GetNamedString("yixin", string.Empty)
        };
    }
}
