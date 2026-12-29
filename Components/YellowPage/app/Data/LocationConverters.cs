/*++

Module Name:

    LocationConverters.cs

Abstract:

    Format the two location selector bindings using strings supplied by
    the YellowPage resource loader.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;
using Windows.UI.Xaml.Data;
using YellowPageUAP.Location;

namespace YellowPageUAP.Common;

internal class LocationNameConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, string language)
    {
        return Convert(value, PackageStrings.GetString)!;
    }

    public object ConvertBack(object value, Type targetType, object parameter, string language)
    {
        // The original one-way binding calls the shared throw helper at RVA 259B70.
        throw new NotImplementedException();
    }

    internal static string? Convert(object? value, Func<string, string> getString)
    {
        return (string?)value switch
        {
            LocalAdminDS.PopularCityGroupName => getString("YPlocation_hot"),
            LocalAdminDS.MyGPSLocGroupName => getString("YPlocation_gps"),
            string name => name,
            null => null,
        };
    }
}

internal class GPSConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, string language)
    {
        return Convert(value, PackageStrings.GetString);
    }

    public object ConvertBack(object value, Type targetType, object parameter, string language)
    {
        // The original one-way binding calls the shared throw helper at RVA 259B70.
        throw new NotImplementedException();
    }

    internal static string Convert(object value, Func<string, string> getString)
    {
        var city = (AdminCity)value;
        if (!city.IsGPSLocation)
        {
            return city.CityName;
        }

        return string.Format(
            CultureInfo.CurrentCulture,
            "{0} - {1}",
            city.CityName,
            getString("YPlocation_gps")
        );
    }
}
