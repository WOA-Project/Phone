/*++

Module Name:

    HY114BasicInfo.cs

Abstract:

    Read a HY114 basic information record and preserve its eight fields
    in the arguments passed to YellowPage when a pinned tile is opened.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Text;
using Windows.Data.Json;
using Windows.Foundation;

namespace YellowPageUAP.DataModel;

public class HY114BasicInfo
{
    public string? ID { get; set; }
    public string? Name { get; set; }
    public string? Tel { get; set; }
    public string? Address { get; set; }
    public string? Logo { get; set; }
    public string? GroupID { get; set; }
    public string? Type { get; set; }
    public string? GlyphValue { get; set; }

    public static HY114BasicInfo FromJson(JsonObject jObj)
    {
        var result = new HY114BasicInfo
        {
            ID = jObj.GetNamedString("id", string.Empty),
            GroupID = jObj.GetNamedString("groupid", string.Empty),
            Logo = jObj.GetNamedString("logo", string.Empty)
        };

        //
        // Only the literal HTTP prefix suppresses expansion. GlyphValue is
        // supplied separately by the caller and is not read from this object.
        //

        if (
            !string.IsNullOrEmpty(result.Logo)
            && !result.Logo.StartsWith("http://", StringComparison.CurrentCulture)
        )
        {
            result.Logo = "http://dianhua.118114.cn" + result.Logo;
        }

        result.Name = jObj.GetNamedString("custName", string.Empty);
        result.Tel = jObj.GetNamedString("tel", string.Empty);
        result.Address = jObj.GetNamedString("address", string.Empty);
        result.Type = jObj.GetNamedString("type", string.Empty);

        return result;
    }

    public override string? ToString() => Name;

    public string ToUriParameterStr()
    {
        var result = new StringBuilder();

        AppendParameter(result, nameof(ID), ID);
        AppendParameter(result, nameof(Name), Name);
        AppendParameter(result, nameof(Tel), Tel);
        AppendParameter(result, nameof(Address), Address);
        AppendParameter(result, nameof(Logo), Logo);
        AppendParameter(result, nameof(GroupID), GroupID);
        AppendParameter(result, nameof(Type), Type);
        AppendParameter(result, nameof(GlyphValue), GlyphValue);

        return result.ToString();
    }

    public void ParseFromUriStr(string url)
    {
        try
        {
            var decoder = new WwwFormUrlDecoder(url);

            ID = decoder.GetFirstValueByName(nameof(ID));
            Name = decoder.GetFirstValueByName(nameof(Name));
            Tel = decoder.GetFirstValueByName(nameof(Tel));
            Address = decoder.GetFirstValueByName(nameof(Address));
            Logo = decoder.GetFirstValueByName(nameof(Logo));
            GroupID = decoder.GetFirstValueByName(nameof(GroupID));
            Type = decoder.GetFirstValueByName(nameof(Type));
            GlyphValue = decoder.GetFirstValueByName(nameof(GlyphValue));
        }
        catch (Exception)
        {
            //
            // The original handler exits at the first decoder failure.
            // Earlier assignments remain visible to the destination page.
            //

            return;
        }
    }

    private static void AppendParameter(StringBuilder result, string key, string? value)
    {
        if (result.Length != 0)
        {
            result.Append('&');
        }

        result.Append(Uri.EscapeDataString(key)).Append('=');

        if (value == null)
        {
            throw new ArgumentNullException();
        }

        //
        // The size limit in .NET Native 1.3 applies to each input string,
        // before escaping. The assembled argument can be longer.
        //

        if (value.Length >= 0xfff0)
        {
            throw UriError("net_uri_SizeLimit");
        }

        if (value.AsSpan().IndexOfAnyInRange('\uD800', '\uDFFF') < 0)
        {
            result.Append(Uri.EscapeDataString(value));
            return;
        }

        AppendWithSurrogates(result, value);
    }

    /// <summary>
    /// The original escaper takes at most 39 non-ASCII characters at once.
    /// When a run ends in a high surrogate it consumes one more code unit,
    /// except for an isolated or terminal high surrogate, which fails.
    /// </summary>
    private static void AppendWithSurrogates(StringBuilder result, ReadOnlySpan<char> value)
    {
        Span<byte> bytes = stackalloc byte[160];

        while (!value.IsEmpty)
        {
            int count = 0;

            while (count < value.Length && char.IsAscii(value[count]))
            {
                ++count;
            }

            if (count != 0)
            {
                result.Append(Uri.EscapeDataString(value[..count]));
                value = value[count..];
                continue;
            }

            while (count < 39 && count < value.Length && !char.IsAscii(value[count]))
            {
                ++count;
            }

            if (char.IsHighSurrogate(value[count - 1]))
            {
                if (count == 1 || count == value.Length)
                {
                    throw UriError("net_uri_BadString");
                }

                ++count;
            }

            int length = Encoding.UTF8.GetBytes(value[..count], bytes);

            foreach (byte octet in bytes[..length])
            {
                result.Append(Uri.HexEscape((char)octet));
            }

            value = value[count..];
        }
    }

    private static UriFormatException UriError(string key) =>
        new(key + ". For more information, visit http://go.microsoft.com/fwlink/?LinkId=623485");
}
