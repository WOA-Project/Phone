/*++

Module Name:

    DistanceConverter.cs

Abstract:

    Formats the Distance and GeoInfo.Distance bindings shared by AddressControl
    and ListItemControl. See CellManager/research/tests/yellowpage/Distance.md.

Environment:

    YellowPage, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;
using System.Numerics;
using Windows.UI.Xaml.Data;

namespace YellowPageUAP.Common;

internal class DistanceConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, string language)
    {
        return Convert(value);
    }

    public object ConvertBack(object value, Type targetType, object parameter, string language)
    {
        // The original one-way binding calls the shared throw helper at RVA 259B70.
        throw new NotImplementedException();
    }

    internal static string Convert(object value)
    {
        double kilometres = (double)value;

        if (kilometres < 0.00001)
        {
            return string.Empty;
        }

        if (kilometres < 1.0)
        {
            return string.Format(
                CultureInfo.CurrentCulture,
                "{0:N0}m",
                RoundNumber(kilometres * 1000.0, 0)
            );
        }

        return string.Format(CultureInfo.CurrentCulture, "{0:N2}km", RoundNumber(kilometres, 2));
    }

    /// <summary>
    /// .NET Native 1.3 first requested 15 significant digits from _ecvt_s and
    /// then rounded the decimal digits for the N format. Both steps round a
    /// discarded 5 up. For example, 1.005 km becomes 1.01km.
    /// </summary>
    private static object RoundNumber(double value, int places)
    {
        if (!double.IsFinite(value))
        {
            return value;
        }

        //
        // The smallest displayed quantity is 0.01 metres. Its binary exponent
        // is -7, so 52 + 7 fractional digits cover every possible input here.
        //

        const int Precision = 15;
        const int FractionDigits = 59;

        string number = value.ToString("F59", CultureInfo.InvariantCulture);
        ReadOnlySpan<char> digits = number.Remove(number.IndexOf('.'), 1).AsSpan().TrimStart('0');
        long significand = long.Parse(digits[..Precision], CultureInfo.InvariantCulture);

        if (digits[Precision] >= '5')
        {
            ++significand;
        }

        int exponent = digits.Length - FractionDigits - Precision;

        if (exponent > 0)
        {
            return significand * BigInteger.Pow(10, exponent);
        }

        decimal amount = significand / (decimal)Math.Pow(10, -exponent);

        return decimal.Round(amount, places, MidpointRounding.AwayFromZero);
    }
}
