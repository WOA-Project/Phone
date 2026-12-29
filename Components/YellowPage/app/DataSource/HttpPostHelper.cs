/*++

Module Name:

    HttpPostHelper.cs

Abstract:

    Construct the original Windows.Web.Http form POST. The caller
    supplies the operation that returns a response to this message.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using Windows.Web.Http;

namespace CommonLibrary;

internal sealed partial class HttpPostHelper
{
    private readonly string _url;
    private readonly List<KeyValuePair<string, string>> _param = new();

    internal HttpPostHelper(string url)
    {
        _url = url;
    }

    internal void AddPostParameter(string name, string value)
    {
        _param.Add(new KeyValuePair<string, string>(name, value));
    }

    internal async Task<HttpResponseMessage?> Post(
        Func<HttpRequestMessage, Task<HttpResponseMessage?>> sendRequest
    )
    {
        try
        {
            if (!Uri.IsWellFormedUriString(_url, UriKind.RelativeOrAbsolute))
            {
                return null;
            }

            var content = new HttpFormUrlEncodedContent(_param);
            var request = new HttpRequestMessage(HttpMethod.Post, new Uri(_url));

            request.Headers.Add("Cache-Control", "no-cache");
            request.Content = content;

            HttpResponseMessage? response = await sendRequest(request);
            if (response != null && response.IsSuccessStatusCode)
            {
                return response;
            }
        }
        catch (Exception)
        {
            //
            // The sender returns a null response for a failed operation.
            //
        }

        return null;
    }
}
