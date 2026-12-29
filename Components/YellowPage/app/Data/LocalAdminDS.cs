/*++

Module Name:

    LocalAdminDS.cs

Abstract:

    Load the YellowPage city groups and locate the first city matching
    a full name or a position.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Threading.Tasks;
using Windows.Storage;

namespace YellowPageUAP.Location;

public class LocalAdminDS
{
    internal const string MyGPSLocGroupName = "\uE1D2";
    internal const string PopularCityGroupName = "#";

    private const double Epsilon = 0.00001;

    private static readonly object _locker = new();
    private static volatile LocalAdminDS? _instance;

    private readonly PinyinGroup _pgGPS = new(MyGPSLocGroupName);

    private LocalAdminDS()
    {
    }

    public ObservableCollection<PinyinGroup> ocPinyin { get; set; } = null!;

    public static LocalAdminDS GetInstance()
    {
        if (_instance == null)
        {
            lock (_locker)
            {
                _instance ??= new LocalAdminDS();
            }
        }

        return _instance;
    }

    public Task<bool> LoadLocalData() => LoadLocalData(ReadLines);

    private static async Task<IEnumerable<string>> ReadLines(Uri uri)
    {
        StorageFile file = await StorageFile.GetFileFromApplicationUriAsync(uri);
        return await FileIO.ReadLinesAsync(file);
    }

    internal async Task<bool> LoadLocalData(Func<Uri, Task<IEnumerable<string>>> readLines)
    {
        if (ocPinyin != null)
        {
            return true;
        }

        var groups = new List<PinyinGroup>();

        try
        {
            var uri = new Uri("ms-appx:///Data/LocalAdminData.txt");
            IEnumerable<string> lines = await readLines(uri);

            foreach (string line in lines)
            {
                AdminCity? city = AdminCity.FromString(line);
                if (city != null)
                {
                    AddAdminToPinyin(groups, city);
                }
            }

            groups.Sort();
            ocPinyin = new ObservableCollection<PinyinGroup>(groups);
            return true;
        }
        catch (Exception)
        {
            //
            // Leave ocPinyin unset so another load can try again.
            //

            return false;
        }
    }

    private void AddAdminToPinyin(List<PinyinGroup> groups, AdminCity city)
    {
        foreach (PinyinGroup group in groups)
        {
            if (group.CityPinyinGroup == city.CityPinyinGroup)
            {
                group.AddCity(city);
                return;
            }
        }

        var newGroup = new PinyinGroup(city.CityPinyinGroup);
        groups.Add(newGroup);
        newGroup.AddCity(city);
    }

    public AdminCity? FindCityByLongName(string? name)
    {
        foreach (PinyinGroup group in ocPinyin)
        {
            foreach (AdminCity city in group.Cities)
            {
                if (string.Equals(city.LongCityName, name, StringComparison.OrdinalIgnoreCase))
                {
                    InsertGPSCity(city);
                    return city;
                }
            }
        }

        InsertGPSCity(null);
        return null;
    }

    public AdminCity? FindCityByPosition(double latitude, double longitude)
    {
        foreach (PinyinGroup group in ocPinyin)
        {
            foreach (AdminCity city in group.Cities)
            {
                //
                // Both comparisons use the same positive threshold.
                // Keep the subtraction and the strict inequalities.
                //

                var bounds = city.BBox;
                if (
                    longitude - bounds.WestLongitude > Epsilon
                    && longitude - bounds.EastLongitude < Epsilon
                    && latitude - bounds.SouthLatitude > Epsilon
                    && latitude - bounds.NorthLatitude < Epsilon
                )
                {
                    InsertGPSCity(city);
                    return city;
                }
            }
        }

        InsertGPSCity(null);
        return null;
    }

    public void InsertGPSCity(AdminCity? city)
    {
        if (ocPinyin == null)
        {
            return;
        }

        if (city == null)
        {
            if (ocPinyin.Contains(_pgGPS))
            {
                ocPinyin.Remove(_pgGPS);
            }

            return;
        }

        //
        // Reuse the same group and city instance. The selector may
        // already be observing the group's Cities collection.
        //

        _pgGPS.ClearAllCities();
        _pgGPS.AddCity(city);

        if (ocPinyin.IndexOf(_pgGPS) < 0)
        {
            ocPinyin.Insert(0, _pgGPS);
        }
    }
}
