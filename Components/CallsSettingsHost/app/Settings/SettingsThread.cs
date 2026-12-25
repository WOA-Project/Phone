/*++

Module Name:

    SettingsThread.cs

Abstract:

    The thread that calls the setting DLLs.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using System.Collections.Concurrent;

namespace CallsSettingsApp;

/// <summary>
/// One MTA thread that makes every call into the setting DLLs. The calls can wait for the phone service, so they
/// stay off the UI thread, and the DLLs keep state in global objects, so they must not overlap.
/// </summary>
internal static class SettingsThread
{
    private static readonly BlockingCollection<Action> Work = [];

    static SettingsThread()
    {
        var thread = new Thread(() =>
        {
            foreach (Action action in Work.GetConsumingEnumerable())
            {
                action();
            }
        })
        {
            IsBackground = true,
            Name = "CallsSettings",
        };
        thread.SetApartmentState(ApartmentState.MTA);
        thread.Start();
    }

    public static void Post(Action action) => Work.Add(action);

    /// <summary>Waits until the work so far is done, for example a setting that has just been changed, but not for a call that hangs.</summary>
    public static void Finish(TimeSpan limit)
    {
        using var done = new ManualResetEventSlim();
        Work.Add(done.Set);
        done.Wait(limit);
    }

    public static Task<T> Run<T>(Func<T> function)
    {
        var done = new TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously);
        Work.Add(() =>
        {
            try
            {
                done.SetResult(function());
            }
            catch (Exception e)
            {
                done.SetException(e);
            }
        });
        return done.Task;
    }
}
