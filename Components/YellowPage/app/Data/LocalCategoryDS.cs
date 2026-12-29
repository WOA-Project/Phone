/*++

Module Name:

    LocalCategoryDS.cs

Abstract:

    Load the three local YellowPage category lists in package order
    and index their glyphs by category code and name.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Threading.Tasks;

using Windows.Data.Json;
using Windows.Storage;

using YellowPageUAP.Common;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

public class LocalCategoryDS
{
    public static Dictionary<string, string> Category2GlyphDict = new();

    public List<CategoryGroups> Groups { get; set; } = null!;

    public Task<bool> GetLocalData() => GetLocalData(ReadText, PackageStrings.GetString);

    private static async Task<string> ReadText(Uri uri)
    {
        StorageFile file = await StorageFile.GetFileFromApplicationUriAsync(uri);
        return await FileIO.ReadTextAsync(file);
    }

    internal async Task<bool> GetLocalData(
        Func<Uri, Task<string>> readText,
        Func<string, string> getString
    )
    {
        try
        {
            var groups = new List<CategoryGroups>();

            string text = await readText(new Uri("ms-appx:///Data/LocalQuickServiceData.json"));
            groups.Add(
                ParseJsonString(
                    text,
                    CategoryTypes.CT_QuickService,
                    '\uEADA',
                    getString("TopCategory_Service")
                )
            );

            text = await readText(new Uri("ms-appx:///Data/LocalHotLineData.json"));
            groups.Add(
                ParseJsonString(
                    text,
                    CategoryTypes.CT_HotLine,
                    '\uE717',
                    getString("TopCategory_Hotline")
                )
            );

            text = await readText(new Uri("ms-appx:///Data/LocalNearbyPOIData.json"));
            groups.Add(
                ParseJsonString(
                    text,
                    CategoryTypes.CT_NearbyPOI,
                    '\uE820',
                    getString("TopCategory_Nearby")
                )
            );

            Groups = groups;
            return true;
        }
        catch (Exception)
        {
            //
            // The original publishes Groups only after all three reads.
            // Completed entries in the shared glyph index remain visible.
            //

            return false;
        }
    }

    private CategoryGroups ParseJsonString(
        string text,
        CategoryTypes type,
        char glyph,
        string name
    )
    {
        JsonArray data = JsonObject.Parse(text).GetNamedArray("data");

        var groups = new CategoryGroups
        {
            CategoryType = type,
            GlyphIcon = glyph,
            GroupName = name,
        };

        for (int index = 0; index < data.Count; index++)
        {
            var group = CategoryGroup.FromJson((JsonValue)data[index], type);

            groups.Items.Add(group);
            GenerateDictionary(group);
        }

        return groups;
    }

    private void GenerateDictionary(CategoryGroup group)
    {
        //
        // A duplicated group code fails the load. Duplicated child
        // names or codes instead retain the first group's glyph.
        //

        Category2GlyphDict.Add(group.GroupCode, group.GlyphIcon);

        foreach (HY114Category category in group.Categories)
        {
            if (!string.IsNullOrEmpty(category.Name))
            {
                Category2GlyphDict.TryAdd(category.Name, group.GlyphIcon);
            }

            if (!string.IsNullOrEmpty(category.Code))
            {
                Category2GlyphDict.TryAdd(category.Code, group.GlyphIcon);
            }
        }
    }

    public static string GetGlyphValue(string key)
    {
        return Category2GlyphDict.TryGetValue(key, out string? glyph) ? glyph : string.Empty;
    }
}
