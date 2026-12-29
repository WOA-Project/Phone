/*++

Module Name:

    PackageStrings.cs

Abstract:

    Resolve category titles and converter strings with the application's
    shared default resource loader.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.ApplicationModel.Resources;

namespace YellowPageUAP.Common;

internal static class PackageStrings
{
    private static readonly ResourceLoader Loader = new();

    internal static string GetString(string key) => Loader.GetString(key);
}
