/*++

Module Name:

    LocalFtuDS.cs

Abstract:

    Pair the first-use controls with their lines from the YellowPage
    resource map in the order expected by FirstTimeUsePage.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.Globalization;
using Windows.UI.Xaml.Controls;
using YellowPageUAP.Common;
using YellowPageUAP.Controls;
using YellowPageUAP.DataModel;

namespace YellowPageUAP.DataSource;

internal class LocalFtuDS
{
    private List<UserControl> FTU_Controls;

    public List<FirstTimeUse> FTU_Datas { get; set; }

    public LocalFtuDS()
    {
        FTU_Datas = new List<FirstTimeUse>();
        FTU_Controls = new List<UserControl>
        {
            new FirstTimeUseControl_0(),
            new FirstTimeUseControl_1(),
            new FirstTimeUseControl_2()
        };
    }

    public bool LoadData()
    {
        try
        {
            for (int page = 0; page < 3; ++page)
            {
                var item = new FirstTimeUse();

                for (int line = 0; line < 2; ++line)
                {
                    string key = string.Format(
                        CultureInfo.CurrentCulture,
                        "YPftu_page{0}_line{1}",
                        page,
                        line
                    );

                    item.Lines[line] = PackageStrings.GetString(key);
                }

                item.FirstTimeUseControl = FTU_Controls[page];
                FTU_Datas.Add(item);
            }

            return true;
        }
        catch (Exception)
        {
            //
            // FirstTimeUsePage assigns ItemsSource only after a successful
            // load. The data source retains any items already appended.
            //

            return false;
        }
    }
}
