/*++

Module Name:

    SuspensionManagerException.cs

Abstract:

    Pass the original save or restore failure to a session caller.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;

namespace YellowPageUAP.Common;

public class SuspensionManagerException : Exception
{
    public SuspensionManagerException()
    {
    }

    public SuspensionManagerException(Exception e)
        : base("SuspensionManager failed", e)
    {
    }
}
