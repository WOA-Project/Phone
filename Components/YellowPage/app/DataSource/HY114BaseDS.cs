/*++

Module Name:

    HY114BaseDS.cs

Abstract:

    Read the service status code before accessing a HY114 result.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using Windows.Data.Json;

namespace YellowPageUAP.DataSource;

public partial class HY114BaseDS
{
    protected string _errorCode = null!;

    //
    // The host supplies the response body for the service and parameters.
    // The parser does not initiate a network request.
    //

    internal Func<string, IReadOnlyDictionary<string, string?>, Task<string?>>? GetResponse { get; set; }

    protected JsonObject? EnsureSuccessStatusCode(string? jsonStr, out string errorCode)
    {
        if (string.IsNullOrEmpty(jsonStr))
        {
            errorCode = "000001";
            return null;
        }

        JsonObject jObj = JsonValue.Parse(jsonStr).GetObject();
        errorCode = jObj.GetNamedString("errorCode", string.Empty);

        return errorCode == ErrorCodeKeys.Success ? jObj : null;
    }
}
