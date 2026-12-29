/*++

Module Name:

    HttpPostHelper.Mock.cs

Abstract:

    Resolve Nearby Numbers test requests against the package resources
    selected by the original PostMock implementation.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Threading.Tasks;
using Windows.Storage;
using Windows.Web.Http;

namespace CommonLibrary;

internal sealed partial class HttpPostHelper
{
    internal async Task<HttpResponseMessage?> PostMock()
    {
        string[] segments = new Uri(_url).Segments;

        if (segments.Length != 3)
        {
            throw new NotImplementedException();
        }

        //
        // Correction is the only test response embedded in the code.
        // Keep the original file names, including the case of infolist.
        //

        string path;

        switch (segments[2])
        {
            case "T9Search":
                path = "ms-appx:///Data/T9Search.json";
                break;

            case "GroupDetail":
                path = "ms-appx:///Data/GroupDetail.json";
                break;

            case "GroupMoreList":
                path = "ms-appx:///Data/GroupMoreList.json";
                break;

            case "Correction":
                return new HttpResponseMessage(HttpStatusCode.Ok)
                {
                    Content = new HttpStringContent("{\"success\":\"000000\"}")
                };

            case "InfoList":
                path = "ms-appx:///Data/infolist.json";
                break;

            case "GroupClass":
                path = "ms-appx:///Data/GroupClass.json";
                break;

            case "GroupCustList":
                path = "ms-appx:///Data/GroupCustList.json";
                break;

            case "ClassforCustList":
                path = "ms-appx:///Data/ClassforCustList.json";
                break;

            case "GroupClass2List":
                path = "ms-appx:///Data/GroupClass2List.json";
                break;

            case "CustDetails":
                path = "ms-appx:///Data/CustDetails.json";
                break;

            case "GroupCustDetail":
                path = "ms-appx:///Data/GroupCustDetail.json";
                break;

            default:
                throw new NotImplementedException("no such a function for testing");
        }

        StorageFile file = await StorageFile.GetFileFromApplicationUriAsync(new Uri(path));
        string text = await FileIO.ReadTextAsync(file);

        return new HttpResponseMessage(HttpStatusCode.Ok)
        {
            Content = new HttpStringContent(text)
        };
    }
}
