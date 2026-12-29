/*++

Module Name:

    PoiDetailPageType.cs

Abstract:

    The Type field used by secondary tiles. The enumeration names are
    serialized verbatim in the launch arguments.

Environment:

    YellowPage, .NET 9 (ARM64)

--*/

namespace YellowPageUAP.Common;

public enum PoiDetailPageType
{
    NearByPoi = 0,
    HotLine = 1,
}
