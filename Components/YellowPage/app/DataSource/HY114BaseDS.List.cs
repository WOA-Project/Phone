/*++

Module Name:

    HY114BaseDS.List.cs

Abstract:

    Recover the shared Nearby Numbers list request, paging and result
    processing. Service responses and position offsets are supplied
    separately by the host.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;
using CommonLibrary;
using Windows.Data.Json;
using Windows.Devices.Geolocation;
using YellowPageUAP.Common;
using YellowPageUAP.DataModel;
using YellowPageUAP.Location;

namespace YellowPageUAP.DataSource;

public partial class HY114BaseDS : IncrementalLoadingBase
{
    private readonly RequestParameterList _postInfo = new();
    private readonly string _service = string.Empty;
    private readonly bool _useMock;
    private bool _hasMoreData = true;
    private int _start;

    protected int _resultCount = 10;

    internal Func<string, RequestParameterList, bool, Task<string?>>? RequestList { get; set; }
    internal Func<Task<BasicGeoposition>>? GetShiftedPosition { get; set; }

    protected HY114BaseDS()
    {
    }

    protected HY114BaseDS(string service, bool useMock)
    {
        _service = service;
        _useMock = useMock;
    }

    protected void AddParam(string key, string? value)
    {
        _postInfo.AddParam(key, value);
    }

    protected void AddParam(string key, int value)
    {
        _postInfo.AddParam(key, value);
    }

    protected void AddParam(string key, double? value)
    {
        if (value.HasValue)
        {
            AddParam(key, HY114CoordinateFormat.Format(value.Value));
        }
    }

    protected void AddLocationParams()
    {
        if (LocationHelper.IsMatched)
        {
            AddParam("regionCode", LocationHelper.AdminCode);
            AddParam("poiX", LocationHelper.Latitude);
            AddParam("poiY", LocationHelper.Longitude);
            AddParam("poiR", 50);
        }
        else
        {
            AddParam("regionCode", Settings.Current.AdminCode);
        }
    }

    protected override bool HasMoreItemsOverride() => _hasMoreData;

    protected void CheckHasMore(int resultCountForThisTime)
    {
        _hasMoreData = resultCountForThisTime >= _resultCount;
    }

    protected override Task<IList<object>> LoadMoreItemsOverrideAsync(
        CancellationToken c,
        uint count
    )
    {
        //
        // Only a concrete list implements the load operation. The
        // original base slot at 0x35E29C jumps to the throw helper.
        //

        throw new NotImplementedException();
    }

    protected async Task<IList<object>> LoadListAsync(
        bool calculateDistance,
        Action<List<HY114NearbyPOI>>? addIcons = null
    )
    {
        //
        // The server takes a one-based page number. It is incremented
        // before each request, independently of the XAML item count.
        //

        ++_start;
        AddParam("start", _start.ToString(CultureInfo.CurrentCulture));

        string? response = await RequestList!(_service, _postInfo, _useMock);
        JsonObject? root = EnsureSuccessStatusCode(response, out _errorCode);
        List<HY114NearbyPOI> points;

        if (root != null && _errorCode == ErrorCodeKeys.Success)
        {
            points = ParseJsonString_NearbyPOIList(root);

            if (calculateDistance && LocationHelper.IsMatched && GetShiftedPosition != null)
            {
                await CalculateDistance_NearbyPOIList(points);
            }

            addIcons?.Invoke(points);
            CheckHasMore(points.Count);
        }
        else
        {
            if (_errorCode != ErrorCodeKeys.ResultIsEmpty)
            {
                RaiseOndataFialed();
            }

            _hasMoreData = false;
            points = new List<HY114NearbyPOI>();
        }

        //
        // The original returns a new typed array for each completed
        // request, including an empty page or an unsuccessful status.
        //

        var result = new HY114NearbyPOI[points.Count];
        points.CopyTo(result);
        return result;
    }

    protected List<HY114NearbyPOI> ParseJsonString_NearbyPOIList(JsonObject jObj)
    {
        var points = new List<HY114NearbyPOI>();
        JsonArray data = jObj.GetNamedArray("data");
        int count = data.Count;

        for (int i = 0; i < count; ++i)
        {
            points.Add(HY114NearbyPOI.FromJson(data[i].GetObject()));
        }

        return points;
    }

    protected void AddDefaultFontIcon_NearbyPOIList(List<HY114NearbyPOI> list)
    {
        //
        // Search results can span categories. The original loop takes
        // the first-level code from each record, at LevelInfo + 0x0C.
        //

        foreach (HY114NearbyPOI point in list)
        {
            point.BasicInfo.GlyphValue = LocalCategoryDS.GetGlyphValue(point.LevelInfo.ClassCode1!);
        }
    }

    protected async Task CalculateDistance_NearbyPOIList(List<HY114NearbyPOI> list)
    {
        BasicGeoposition position = await GetShiftedPosition!();

        if (position.Latitude == 0 && position.Longitude == 0)
        {
            position = new BasicGeoposition
            {
                Latitude = LocationHelper.Latitude,
                Longitude = LocationHelper.Longitude
            };
        }

        foreach (HY114NearbyPOI point in list)
        {
            var destination = new BasicGeoposition
            {
                Latitude = point.GeoInfo.Latitude,
                Longitude = point.GeoInfo.Longitude
            };

            point.GeoInfo.Distance = Utils.CalculateDistance(position, destination);
        }
    }
}
