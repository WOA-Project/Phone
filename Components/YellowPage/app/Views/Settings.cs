/*++

Module Name:

    Settings.cs

Abstract:

    Retain the application settings used for the selected city, last
    position and phone number. Only CityName raises a notification.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.ComponentModel;
using Windows.Storage;

namespace YellowPageUAP;

public class Settings : INotifyPropertyChanged
{
    private const string SettingKey_CityName = "CityName";
    private const string SettingKey_AdminCode = "AdminCode";
    private const string SettingKey_Latitude = "Latitude";
    private const string SettingKey_Longitude = "Longitude";
    private const string SettingKey_PhoneNumber = "PhoneNumber";

    private readonly ApplicationDataContainer _settings = ApplicationData.Current.LocalSettings;

    public static Settings Current { get; private set; } = new();

    public event PropertyChangedEventHandler? PropertyChanged;

    public string CityName
    {
        get => ReadString(SettingKey_CityName, "北京");
        set
        {
            _settings.Values[SettingKey_CityName] = value;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(SettingKey_CityName));
        }
    }

    public string AdminCode
    {
        get => ReadString(SettingKey_AdminCode, "110000");
        set => _settings.Values[SettingKey_AdminCode] = value;
    }

    //
    // Both getters in the original image use the same fallback double.
    //

    public double Latitude
    {
        get => ReadCoordinate(SettingKey_Latitude);
        set => _settings.Values[SettingKey_Latitude] = value;
    }

    public double Longitude
    {
        get => ReadCoordinate(SettingKey_Longitude);
        set => _settings.Values[SettingKey_Longitude] = value;
    }

    public string PhoneNumber
    {
        get => ReadString(SettingKey_PhoneNumber, "13901234567");
        set => _settings.Values[SettingKey_PhoneNumber] = value;
    }

    private double ReadCoordinate(string key)
    {
        _settings.Values.TryGetValue(key, out object? value);
        return value == null ? 39.9094 : (double)value;
    }

    private string ReadString(string key, string fallback)
    {
        _settings.Values.TryGetValue(key, out object? value);
        string? text = value as string;
        return string.IsNullOrEmpty(text) ? fallback : text;
    }
}
