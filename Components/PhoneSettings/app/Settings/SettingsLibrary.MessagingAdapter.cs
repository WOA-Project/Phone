/*++

Module Name:

    SettingsLibrary.MessagingAdapter.cs

Abstract:

    Checks that the messaging settings have a working adapter before the app uses them.

Environment:

    UWP app with WinUI 2, .NET 9 (ARM64)

--*/

namespace PhoneSettings;

internal static partial class SettingsLibrary
{
    private const string Messaging = "SystemSettings_Messaging_";
    private const string Sim1Navigation = Messaging + "Sim1Navigation";

    private static int openingThread,
        messagingSims,
        messagingError;

    private static long messagingRetry;

    //
    // Keep only the identities of the helpers. The DLL owns the references.
    //

    private static nint startingHelper,
        firstHelper,
        secondHelper;

    /// <summary>
    /// The 19041 DLL registers a handler synchronously. GetSetting and IsUpdating both report
    /// success even if registration failed. All 40 handlers can then dereference a null adapter.
    /// </summary>
    private static int GetMessagingSetting(string id, out SettingItem? item)
    {
        item = null;

        if (
            Interlocked.CompareExchange(ref openingThread, Environment.CurrentManagedThreadId, 0)
            != 0
        )
        {
            return NotFound;
        }

        SettingItem? registration = null;

        try
        {
            if (Volatile.Read(ref firstHelper) == 0)
            {
                if (messagingError < 0 && Environment.TickCount64 < messagingRetry)
                {
                    return messagingError;
                }

                int ready = PrepareMessaging(out messagingSims);

                if (ready < 0)
                {
                    return RetryMessagingLater(ready);
                }
            }

            //
            // Sim1Navigation registers without changing the selected provider. Keep it alive
            // while acquiring the requested handler. Its own getters need the adapter too.
            //

            int hr = GetSetting(Messaging, Sim1Navigation, out registration);

            if (hr < 0 || registration == null || Volatile.Read(ref firstHelper) == 0)
            {
                return RetryMessagingLater(hr < 0 ? hr : NotFound);
            }

            messagingError = 0;

            //
            // Some SIM 2 constructors select provider 10 even when there is no second adapter.
            // That would leave previously acquired settings pointing at a null adapter too.
            //

            if (
                (id.EndsWith('2') || id == Messaging + "Sim2Navigation")
                && (messagingSims < 2 || Volatile.Read(ref secondHelper) == 0)
            )
            {
                return NotFound;
            }

            if (id == Sim1Navigation)
            {
                item = registration;
                registration = null;

                return hr;
            }

            return GetSetting(Messaging, id, out item);
        }
        finally
        {
            registration?.Close();
            startingHelper = 0;
            Volatile.Write(ref openingThread, 0);
        }
    }

    private static int RetryMessagingLater(int error)
    {
        messagingRetry = Environment.TickCount64 + 10000;

        return messagingError = error;
    }

    /// <summary>
    /// Only the helper that the DLL creates on the settings thread belongs to this registration.
    /// PrepareMessaging uses a separate helper to check the services.
    /// </summary>
    private static void MessagingHelperCreated(nint helper)
    {
        if (Volatile.Read(ref openingThread) == Environment.CurrentManagedThreadId)
        {
            startingHelper = helper;
        }
    }

    /// <summary>
    /// The adapter asks about SMS center number support once, before subscribing.
    /// </summary>
    private static void MessagingHelperStarting(nint helper, uint provider)
    {
        if (
            Volatile.Read(ref openingThread) != Environment.CurrentManagedThreadId
            || helper == 0
            || helper != startingHelper
        )
        {
            return;
        }

        startingHelper = 0;

        if (provider == 0)
        {
            Volatile.Write(ref firstHelper, helper);
        }
        else if (provider == 10)
        {
            Volatile.Write(ref secondHelper, helper);
        }
    }

    /// <summary>
    /// If either subscription fails the DLL calls ShutDown before returning from registration.
    /// It does the same on rollback of a dual-SIM start and on release of the last handler.
    /// </summary>
    private static void MessagingHelperStopped(nint helper)
    {
        Interlocked.CompareExchange(ref firstHelper, 0, helper);
        Interlocked.CompareExchange(ref secondHelper, 0, helper);
    }
}
