/*++

Module Name:

    PageState.cs

Abstract:

    Pass navigation parameters and the per-page state between a
    NavigationHelper and its page.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;

namespace YellowPageUAP.Common;

public delegate void LoadStateEventHandler(object sender, LoadStateEventArgs e);

public delegate void SaveStateEventHandler(object sender, SaveStateEventArgs e);

public class LoadStateEventArgs : EventArgs
{
    public object? NavigationParameter { get; private set; }
    public Dictionary<string, object>? PageState { get; private set; }

    public LoadStateEventArgs(object? navigationParameter, Dictionary<string, object>? pageState)
    {
        NavigationParameter = navigationParameter;
        PageState = pageState;
    }
}

public class SaveStateEventArgs : EventArgs
{
    public Dictionary<string, object> PageState { get; private set; }

    public SaveStateEventArgs(Dictionary<string, object> pageState)
    {
        PageState = pageState;
    }
}
