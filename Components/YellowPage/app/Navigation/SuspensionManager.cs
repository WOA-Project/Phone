/*++

Module Name:

    SuspensionManager.cs

Abstract:

    Retain per-frame navigation state. A registered frame shares that
    state through the session dictionary. An unregistered frame keeps
    its state in an attached property on the frame itself.

Environment:

    YellowPage, UWP, .NET 9 (ARM64)

--*/

using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.Serialization;
using System.Threading.Tasks;
using Windows.Storage;
using Windows.Storage.Streams;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;

namespace YellowPageUAP.Common;

internal sealed class SuspensionManager
{
    private static Dictionary<string, object> _sessionState = new();
    private static readonly List<Type> _knownTypes = new();
    private const string sessionStateFilename = "_sessionState.xml";

    private static readonly DependencyProperty FrameSessionStateKeyProperty =
        DependencyProperty.RegisterAttached(
            "_FrameSessionStateKey",
            typeof(string),
            typeof(SuspensionManager),
            null
        );

    private static readonly DependencyProperty FrameSessionBaseKeyProperty =
        DependencyProperty.RegisterAttached(
            "_FrameSessionBaseKeyParams",
            typeof(string),
            typeof(SuspensionManager),
            null
        );

    private static readonly DependencyProperty FrameSessionStateProperty =
        DependencyProperty.RegisterAttached(
            "_FrameSessionState",
            typeof(Dictionary<string, object>),
            typeof(SuspensionManager),
            null
        );

    private static readonly List<WeakReference<Frame>> _registeredFrames = new();

    public static Dictionary<string, object> SessionState => _sessionState;
    public static List<Type> KnownTypes => _knownTypes;

    public static async Task SaveAsync()
    {
        try
        {
            foreach (var reference in _registeredFrames)
            {
                if (reference.TryGetTarget(out var frame))
                {
                    SaveFrameNavigationState(frame);
                }
            }

            //
            // Serialize the entire session before replacing the old file.
            //

            var sessionData = new MemoryStream();
            var serializer = new DataContractSerializer(
                typeof(Dictionary<string, object>),
                _knownTypes
            );
            serializer.WriteObject(sessionData, _sessionState);

            StorageFile file = await ApplicationData.Current.LocalFolder.CreateFileAsync(
                sessionStateFilename,
                CreationCollisionOption.ReplaceExisting
            );

            using (Stream fileStream = await file.OpenStreamForWriteAsync())
            {
                sessionData.Seek(0, SeekOrigin.Begin);
                await sessionData.CopyToAsync(fileStream);
            }
        }
        catch (Exception e)
        {
            throw new SuspensionManagerException(e);
        }
    }

    public static async Task RestoreAsync(string? sessionBaseKey = null)
    {
        _sessionState = new Dictionary<string, object>();

        try
        {
            StorageFile file = await ApplicationData.Current.LocalFolder.GetFileAsync(
                sessionStateFilename
            );

            using (IInputStream input = await file.OpenSequentialReadAsync())
            {
                var serializer = new DataContractSerializer(
                    typeof(Dictionary<string, object>),
                    _knownTypes
                );

                _sessionState = (Dictionary<string, object>)serializer.ReadObject(input.AsStreamForRead())!;
            }

            //
            // Replace the shared dictionary for every session. Only frames
            // in the requested session discard their cached state.
            //

            foreach (var reference in _registeredFrames)
            {
                if (reference.TryGetTarget(out var frame) &&
                    (string?)frame.GetValue(FrameSessionBaseKeyProperty) == sessionBaseKey)
                {
                    frame.ClearValue(FrameSessionStateProperty);
                    RestoreFrameNavigationState(frame);
                }
            }
        }
        catch (Exception e)
        {
            throw new SuspensionManagerException(e);
        }
    }

    public static void RegisterFrame(
        Frame frame,
        string sessionStateKey,
        string? sessionBaseKey = null
    )
    {
        if (frame.GetValue(FrameSessionStateKeyProperty) != null)
        {
            throw new InvalidOperationException(
                "Frames can only be registered to one session state key"
            );
        }

        if (frame.GetValue(FrameSessionStateProperty) != null)
        {
            throw new InvalidOperationException(
                "Frames must be either be registered before accessing frame session state, " +
                "or not registered at all"
            );
        }

        if (!string.IsNullOrEmpty(sessionBaseKey))
        {
            frame.SetValue(FrameSessionBaseKeyProperty, sessionBaseKey);
            sessionStateKey = sessionBaseKey + "_" + sessionStateKey;
        }

        frame.SetValue(FrameSessionStateKeyProperty, sessionStateKey);
        _registeredFrames.Add(new WeakReference<Frame>(frame));

        RestoreFrameNavigationState(frame);
    }

    public static void UnregisterFrame(Frame frame)
    {
        //
        // The frame retains both attached properties after unregistering.
        //

        SessionState.Remove((string)frame.GetValue(FrameSessionStateKeyProperty)!);
        _registeredFrames.RemoveAll(reference =>
            !reference.TryGetTarget(out var target) || target == frame
        );
    }

    public static Dictionary<string, object> SessionStateForFrame(Frame frame)
    {
        var state = (Dictionary<string, object>?)frame.GetValue(FrameSessionStateProperty);
        if (state != null)
        {
            return state;
        }

        string? key = (string?)frame.GetValue(FrameSessionStateKeyProperty);
        if (key == null)
        {
            state = new Dictionary<string, object>();
        }
        else
        {
            if (!SessionState.ContainsKey(key))
            {
                SessionState[key] = new Dictionary<string, object>();
            }

            state = (Dictionary<string, object>)SessionState[key];
        }

        frame.SetValue(FrameSessionStateProperty, state);
        return state;
    }

    private static void RestoreFrameNavigationState(Frame frame)
    {
        var state = SessionStateForFrame(frame);
        if (state.ContainsKey("Navigation"))
        {
            frame.SetNavigationState((string)state["Navigation"]);
        }
    }

    private static void SaveFrameNavigationState(Frame frame)
    {
        var state = SessionStateForFrame(frame);
        state["Navigation"] = frame.GetNavigationState();
    }
}
