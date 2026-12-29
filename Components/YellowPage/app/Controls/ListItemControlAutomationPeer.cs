/*++

Module Name:

    ListItemControlAutomationPeer.cs

Abstract:

    Expose the result row as a ListViewItem. Invoking the row from
    accessibility follows the same path as tapping its name and number.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml.Automation.Peers;
using Windows.UI.Xaml.Automation.Provider;

namespace YellowPageUAP.Controls;

public partial class ListItemControlAutomationPeer : FrameworkElementAutomationPeer, IInvokeProvider
{
    public ListItemControlAutomationPeer(ListItemControl owner)
        : base(owner)
    {
    }

    public void Invoke()
    {
        (Owner as ListItemControl)!.OnCallTappedInternal();
    }

    protected override AutomationControlType GetAutomationControlTypeCore()
    {
        return AutomationControlType.ListItem;
    }

    protected override string GetClassNameCore()
    {
        return "ListViewItem";
    }

    protected override object GetPatternCore(PatternInterface patternInterface)
    {
        if (patternInterface == PatternInterface.Invoke)
        {
            return this;
        }

        return base.GetPatternCore(patternInterface);
    }
}
