/*++

Module Name:

    HY114ListService.cs

Abstract:

    Connect the original HY114 list parameters and form fields to
    the response decoder used by the search and category lists.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Text;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.Storage.Streams;
using Windows.Web.Http;

namespace YellowPageUAP.DataSource;

internal sealed class HY114ListService
{
    private readonly string? _applicationHardwareId;
    private readonly Func<string, (string AppKey, string Info)> _prepareForm;
    private readonly Func<HttpRequestMessage, Task<HttpResponseMessage?>> _sendRequest;

    //
    // The host supplies these dependencies. Constructing the list
    // service does not obtain a device identifier or create a client.
    //

    internal HY114ListService(
        string? applicationHardwareId,
        Func<string, (string AppKey, string Info)> prepareForm,
        Func<HttpRequestMessage, Task<HttpResponseMessage?>> sendRequest
    )
    {
        _applicationHardwareId = applicationHardwareId;
        _prepareForm = prepareForm;
        _sendRequest = sendRequest;
    }

    internal async Task<string?> PostRequest(
        string service,
        RequestParameterList parameters,
        bool useMock
    )
    {
        try
        {
            var form = _prepareForm(parameters.FormatRequest(_applicationHardwareId));
            var request = new HttpPostHelper("http://ms.118114.net:9080/hy114/" + service);

            request.AddPostParameter("appKey", form.AppKey);
            request.AddPostParameter("info", form.Info);

            HttpResponseMessage? response = useMock
                ? await request.PostMock()
                : await request.Post(_sendRequest);

            //
            // The sender accepts successful HTTP statuses. PostRequest
            // has a second, narrower check at 0x2AF62A before reading
            // the content as a UTF-8 byte buffer.
            //

            if (response != null && response.StatusCode == HttpStatusCode.Ok)
            {
                IBuffer buffer = await response.Content.ReadAsBufferAsync();
                return Encoding.UTF8.GetString(buffer.ToArray(), 0, (int)buffer.Length);
            }
        }
        catch
        {
            //
            // Return the empty string to EnsureSuccessStatusCode.
            // JSON parsing takes place outside this exception handler.
            //
        }

        return string.Empty;
    }
}
