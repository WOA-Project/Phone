/*++

Module Name:

    PinyinGroup.cs

Abstract:

    Collect cities under the first character of the grouping field and
    compare groups for the location selector.

Environment:

    User mode, .NET 9

--*/

using System;
using System.Collections.ObjectModel;

namespace YellowPageUAP.Location;

public class PinyinGroup : IComparable<PinyinGroup>
{
    public PinyinGroup(string pinyin)
    {
        CityPinyinGroup = pinyin;
    }

    public string CityPinyinGroup { get; set; }
    public ObservableCollection<AdminCity> Cities { get; set; } = null!;

    public void AddCity(AdminCity city)
    {
        Cities ??= new ObservableCollection<AdminCity>();
        Cities.Add(city);
    }

    public void ClearAllCities()
    {
        Cities?.Clear();
    }

    public int CompareTo(PinyinGroup? other)
    {
        //
        // The comparer uses the literal Chinese heading. The separate
        // '#' key in the packaged table follows the normal comparison.
        //

        const string HotCity = "热门城市";

        if (string.Equals(CityPinyinGroup, HotCity, StringComparison.OrdinalIgnoreCase))
        {
            return -1;
        }

        if (string.Equals(other!.CityPinyinGroup, HotCity, StringComparison.OrdinalIgnoreCase))
        {
            return 1;
        }

        return string.Compare(CityPinyinGroup, other.CityPinyinGroup, StringComparison.CurrentCulture);
    }
}
