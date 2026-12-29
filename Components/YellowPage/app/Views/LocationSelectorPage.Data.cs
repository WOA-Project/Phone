/*++

Module Name:

    LocationSelectorPage.Data.cs

Abstract:

    Bind the original city list and its zoomed-out group index to the
    collection view declared by the location selector page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System.Threading.Tasks;

namespace YellowPageUAP.Views;

public sealed partial class LocationSelectorPage
{
    private async Task LoadData()
    {
        if (await ds.LoadLocalData())
        {
            //
            // The city list already binds to cvs_Pinyin in XAML. The
            // zoomed-out index uses the groups of the resulting view.
            //

            cvs_Pinyin.Source = ds.ocPinyin;
            lv_PinyinGroup.ItemsSource = cvs_Pinyin.View.CollectionGroups;
        }
    }
}
