/*++

Module Name:

    AdminCity.cs

Abstract:

    Parse one line of LocalAdminData.txt and expose the city name and
    location state used by LocationSelectorPage.

Environment:

    User mode, .NET 9

--*/

using System;
using System.ComponentModel;

using YellowPageUAP.DataModel;

namespace YellowPageUAP.Location;

public class AdminCity : INotifyPropertyChanged
{
    private bool _isGpsLocation;

    public string ProvinceName = null!;
    public string ProvinceCode = null!;
    public string LongCityName = null!;
    public string CityCode = null!;
    public string CityPinyin = null!;
    public string CityPinyinGroup = null!;

    public string CityName { get; set; } = null!;
    public BoundingBox BBox { get; set; } = null!;

    public bool IsGPSLocation
    {
        get => _isGpsLocation;
        set
        {
            _isGpsLocation = value;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(IsGPSLocation)));
        }
    }

    public event PropertyChangedEventHandler? PropertyChanged;

    public static AdminCity? FromString(string line)
    {
        string[] fields = line.Split('\t');
        if (fields.Length != 11)
        {
            return null;
        }

        //
        // An empty grouping field fails Substring in the original
        // parser. Skip that row as well as rows with invalid bounds.
        //

        try
        {
            return new AdminCity
            {
                ProvinceCode = fields[0],
                ProvinceName = fields[1],
                CityCode = fields[2],
                LongCityName = fields[3],
                CityName = fields[4],
                CityPinyin = fields[5],
                CityPinyinGroup = fields[6].Substring(0, 1),
                BBox = BoundingBox.FromArray(fields[7..])!,
            };
        }
        catch (Exception error) when (
            error is ArgumentOutOfRangeException or FormatException or OverflowException
        )
        {
            return null;
        }
    }

    public override string ToString() => CityName;
}
