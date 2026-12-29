/*++

Module Name:

    PageConverter.cs

Abstract:

    The converters of the original pages.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.Storage.Streams;

namespace CallsSettingsApp;

/// <summary>The converters of the original pages, chosen by the parameter of the binding.</summary>
public sealed partial class PageConverter : IValueConverter
{
    public object? Convert(object? value, Type targetType, object? parameter, string language)
    {
        string text = value as string ?? "";
        return parameter switch
        {
            "Text" => value is string ? Texts.Resolve(text) : value?.ToString() ?? "",
            "Visible" => value is true ? Visibility.Visible : Visibility.Collapsed,
            "Hidden" => value is true ? Visibility.Collapsed : Visibility.Visible, // unknown counts as false
            "HasText" => text.Length == 0 ? Visibility.Collapsed : Visibility.Visible,
            "True" => value is true,
            "False" => value is not true,
            "Template" => text.Length != 0
            && Application.Current.Resources.TryGetValue(text, out object? template)
                ? template as DataTemplate
                : null,
            "Image" => Pictures.Load(value),
            "Password" => value is true ? new string('●', 8) : "",
            "Index" => value switch
            {
                int number => number,
                uint number => (int)number,
                _ => -1,
            },
            "Glyph" => text.Length == 1 ? text : "",
            "Source" => text switch
            {
                "User" => "\uE77B",
                "Admin" => "\uE7EF",
                _ => "\uEC05",
            },
            string name when name.StartsWith("Format:", StringComparison.Ordinal) => (
                Texts.Find(name[7..]) ?? "%1"
            )
                .Replace("%1!s!", text)
                .Replace("%1", text),
            _ => value,
        };
    }

    public object? ConvertBack(
        object? value,
        Type targetType,
        object? parameter,
        string language
    ) =>
        parameter switch
        {
            "True" => value is true,
            "False" => value is not true,
            _ => value,
        };
}
