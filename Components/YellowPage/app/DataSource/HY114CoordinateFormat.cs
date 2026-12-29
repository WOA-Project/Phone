/*++

Module Name:

    HY114CoordinateFormat.cs

Abstract:

    Retain the general double format used by .NET Native 1.3 when
    converting nullable coordinates to request parameter strings.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Globalization;

namespace YellowPageUAP.DataSource;

internal static class HY114CoordinateFormat
{
    internal static string Format(double value)
    {
        if (value == 0)
        {
            return "0";
        }

        //
        // The original _ecvt_s rounds an exact midpoint away from zero.
        // G15 on the current runtime rounds ties to even. For an exact
        // tie, move one representable step toward the larger magnitude.
        // This step is smaller than one unit in the fifteenth digit.
        //

        if (double.IsFinite(value) && IsMidpoint(Math.Abs(value)))
        {
            value = value < 0 ? Math.BitDecrement(value) : Math.BitIncrement(value);
        }

        return value.ToString("G15", CultureInfo.CurrentCulture);
    }

    private static bool IsMidpoint(double magnitude)
    {
        //
        // An exact binary64 coefficient requires at most 768 significant
        // decimal digits. The invariant E format has one digit before
        // the point and 767 after it, followed by the exponent.
        //

        const int Precision = 15;
        const int FractionDigits = 767;

        string number = magnitude.ToString("E767", CultureInfo.InvariantCulture);

        return number[Precision + 1] == '5'
            && number.AsSpan(Precision + 2, FractionDigits - Precision).IndexOfAnyExcept('0') < 0;
    }
}
