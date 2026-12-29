/*++

Module Name:

    Protocol.cs

Abstract:

    Decode the input field of a YellowPage URI and classify search text.

Environment:

    YellowPage, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Net;

namespace YellowPageUAP.Activation;

internal static class Protocol
{
    private static readonly char[] Separators = { '=', '&', '?', ':' };

    internal static string? GetInput(Uri uri)
    {
        //
        // The application splits the entire escaped address after the
        // scheme. Delimiters in the path participate in the same split.
        //

        var fields = new Dictionary<string, string>();
        fields.Add("scheme", uri.Scheme);

        string[] parts = uri.AbsoluteUri.Substring(uri.Scheme.Length)
            .Split(Separators, StringSplitOptions.RemoveEmptyEntries);

        //
        // Preserve the original pairing, including an unmatched final
        // key. Dictionary.Add also preserves duplicate key failures.
        //

        for (int index = 0; index < parts.Length; index += 2)
        {
            string value = index + 1 < parts.Length ? parts[index + 1] : string.Empty;

            fields.Add(parts[index], value);
        }

        if (!fields.TryGetValue("input", out string? input))
        {
            return null;
        }

        return WebUtility.UrlDecode(input);
    }

    internal static bool IsT9(string input)
    {
        //
        // The caller has already discarded empty input. The original
        // predicate tests each UTF-16 code unit against ASCII digits,
        // irrespective of the method field sent by Phone.
        //

        foreach (char character in input)
        {
            if (character < '0' || character > '9')
            {
                return false;
            }
        }

        return true;
    }
}
