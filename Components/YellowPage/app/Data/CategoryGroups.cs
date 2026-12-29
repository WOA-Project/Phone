/*++

Module Name:

    CategoryGroups.cs

Abstract:

    Read the category and service entries from the YellowPage packaged
    data files, retaining the names bound by the original pages.

Environment:

    User mode, .NET 9

--*/

using System.Collections.Generic;
using System.Collections.ObjectModel;

using Windows.Data.Json;

namespace YellowPageUAP.DataModel;

public enum CategoryTypes
{
    CT_QuickService = 0,
    CT_HotLine = 1,
    CT_NearbyPOI = 2,
    CT_QuickService_Page = 3,
    CT_QuickServce_Url = 4,
}

public class CategoryGroups
{
    public CategoryTypes CategoryType { get; set; }
    public string GroupName { get; set; } = null!;
    public char GlyphIcon { get; set; }
    public ObservableCollection<CategoryGroup> Items { get; set; } = new();
}

public class CategoryGroup
{
    public CategoryGroup()
    {
    }

    public CategoryGroup(string text)
    {
        Categories = new List<HY114Category>();
        GlyphText = text;
    }

    public string GlyphText { get; set; } = null!;
    public string GroupCode { get; set; } = null!;
    public string GlyphIcon { get; set; } = null!;
    public double Size { get; set; }
    public List<HY114Category> Categories { get; set; } = null!;

    public void AddCategory(HY114Category category)
    {
        Categories.Add(category);
    }

    public static CategoryGroup FromJson(JsonValue value, CategoryTypes type)
    {
        JsonObject item = value.GetObject();
        var group = new CategoryGroup
        {
            GroupCode = item.GetNamedString("CODE1", string.Empty),
            GlyphText = item.GetNamedString("NAME1", string.Empty),
            GlyphIcon = item.GetNamedString("LOGO", string.Empty),
            Categories = new List<HY114Category>(),
        };

        JsonArray? categories = item.GetNamedArray("data", null!);
        if (categories != null)
        {
            for (int index = 0; index < categories.Count; index++)
            {
                var category = HY114Category.FromJson(
                    (JsonValue)categories[index],
                    "classCode2",
                    "classname2",
                    type
                );

                group.AddCategory(category);
            }
        }

        return group;
    }

    public override string ToString() => GlyphText;
}

public class HY114Category
{
    public string Code { get; set; } = null!;
    public string Name { get; set; } = null!;
    public string Logo { get; set; } = null!;
    public string Url { get; set; } = null!;
    public string Page { get; set; } = null!;
    public CategoryTypes Type { get; set; }

    //
    // Type2 distinguishes a page from a link only when exactly one
    // field is populated. It does not depend on the parent category.
    //

    public CategoryTypes Type2
    {
        get
        {
            if (string.IsNullOrEmpty(Url) && !string.IsNullOrEmpty(Page))
            {
                return CategoryTypes.CT_QuickService_Page;
            }

            if (!string.IsNullOrEmpty(Url) && string.IsNullOrEmpty(Page))
            {
                return CategoryTypes.CT_QuickServce_Url;
            }

            return CategoryTypes.CT_QuickService;
        }
    }

    public static HY114Category FromJson(
        JsonValue value,
        string codeKey,
        string nameKey,
        CategoryTypes type
    )
    {
        JsonObject item = value.GetObject();

        return new HY114Category
        {
            Code = item.GetNamedString(codeKey, string.Empty),
            Name = item.GetNamedString(nameKey, string.Empty),
            Logo = item.GetNamedString("LOGO", string.Empty),
            Url = item.GetNamedString("website2", string.Empty),
            Page = item.GetNamedString("page2", string.Empty),
            Type = type,
        };
    }

    public override string ToString() => Name;
}
