/*++

Module Name:

    RequestParameterList.cs

Abstract:

    Preserve the original ordering and formatting of the string and
    integer fields in a Nearby Numbers request.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Text;

namespace CommonLibrary;

public class RequestParameterList
{
    private readonly List<KeyValuePair<string, string?>> _listStringParam = new();
    private readonly List<KeyValuePair<string, int>> _listIntParam = new();

    internal IReadOnlyList<KeyValuePair<string, string?>> Strings => _listStringParam;
    internal IReadOnlyList<KeyValuePair<string, int>> Integers => _listIntParam;

    public void AddParam(string key, string? value)
    {
        Replace(_listStringParam, key, value);
    }

    public void AddParam(string key, int value)
    {
        Replace(_listIntParam, key, value);
    }

    private static void Replace<T>(List<KeyValuePair<string, T>> fields, string key, T value)
    {
        //
        // The original removes the first matching pair, then appends
        // the replacement using the caller's spelling of the key.
        //

        int index = fields.FindIndex(field =>
            string.Equals(field.Key, key, StringComparison.OrdinalIgnoreCase)
        );

        if (index >= 0)
        {
            fields.RemoveAt(index);
        }

        fields.Add(new KeyValuePair<string, T>(key, value));
    }

    internal string FormatRequest(string? applicationHardwareId)
    {
        //
        // The original constructor inserts ASHWID first. The host
        // provides it separately from the page-specific parameters.
        // Keep the source list intact across subsequent page loads.
        //

        var fields = new RequestParameterList();
        fields.AddParam("ASHWID", applicationHardwareId);

        foreach (var field in _listStringParam)
        {
            fields.AddParam(field.Key, field.Value);
        }

        fields._listIntParam.AddRange(_listIntParam);
        return fields.ToJSONString();
    }

    private string ToJSONString()
    {
        //
        // The formatter at 0x2B0720 interpolates the original strings
        // directly, including quotes and backslashes. Integer fields
        // follow all string fields and have no surrounding quotes.
        //

        var text = new StringBuilder("{");

        foreach (var field in _listStringParam)
        {
            text.AppendFormat("\"{0}\":\"{1}\",", field.Key, field.Value);
        }

        foreach (var field in _listIntParam)
        {
            text.AppendFormat("\"{0}\":{1},", field.Key, field.Value);
        }

        text.Remove(text.Length - 1, 1);
        text.Append('}');
        return text.ToString();
    }
}
