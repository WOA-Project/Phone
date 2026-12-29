/*++

Module Name:

    VisibilityConverters.cs

Abstract:

    Implement both directions of the visibility converters declared in
    the YellowPage style dictionary.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Data;

namespace YellowPageUAP.Common;

internal class BoolToVisibleConverters : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, string language)
    {
        return (bool)value ? Visibility.Visible : Visibility.Collapsed;
    }

    public object ConvertBack(object value, Type targetType, object parameter, string language)
    {
        return (Visibility)value == Visibility.Visible;
    }
}

internal class BoolToCollapsedConverters : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, string language)
    {
        return (bool)value ? Visibility.Collapsed : Visibility.Visible;
    }

    public object ConvertBack(object value, Type targetType, object parameter, string language)
    {
        return (Visibility)value == Visibility.Collapsed;
    }
}
