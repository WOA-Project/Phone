/*++

Module Name:

    MapCustomControlAutomationPeer.cs

Abstract:

    Expose the map as a ListViewItem and route an automation invocation
    through the same handler as a tap on the map overlay.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using Windows.UI.Xaml.Automation.Peers;
using Windows.UI.Xaml.Automation.Provider;

namespace YellowPageUAP.Controls;

public partial class MapCustomControlAutomationPeer : FrameworkElementAutomationPeer, IInvokeProvider
{
    public MapCustomControlAutomationPeer(MapCustomControl owner)
        : base(owner)
    {
    }

    public void Invoke()
    {
        (Owner as MapCustomControl)!.MapTappedInternal();
    }

    protected override object GetPatternCore(PatternInterface patternInterface)
    {
        if (patternInterface == PatternInterface.Invoke)
        {
            return this;
        }

        return base.GetPatternCore(patternInterface);
    }

    protected override AutomationControlType GetAutomationControlTypeCore()
    {
        return AutomationControlType.ListItem;
    }

    protected override string GetClassNameCore()
    {
        return "ListViewItem";
    }

    protected override string GetNameCore()
    {
        return base.GetNameCore();
    }
}
