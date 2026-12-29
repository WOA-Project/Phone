/*++

Module Name:

    CameraPreview.cs

Abstract:

    The picture of the camera while the code of an eSIM is scanned.

Environment:

    WinUI 3 desktop app, .NET 9 (ARM64)

--*/

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.Media.Capture;
using Windows.Media.Capture.Frames;
using Windows.Media.Core;
using Windows.System.Display;

namespace CallsSettingsApp;

/// <summary>
/// The CameraPreviewControl of the eSIM page. It only shows the picture: NetworkMobileSettings.dll itself owns the
/// scanner and turns the code into the activation code. It names the camera while scanning and clears the name afterwards.
/// </summary>
public sealed partial class CameraPreview : ContentControl
{
    public static readonly DependencyProperty VideoDeviceIdProperty = DependencyProperty.Register(
        nameof(VideoDeviceId),
        typeof(string),
        typeof(CameraPreview),
        new PropertyMetadata("", (sender, _) => ((CameraPreview)sender).Restart())
    );
    public string VideoDeviceId
    {
        get => (string)GetValue(VideoDeviceIdProperty);
        set => SetValue(VideoDeviceIdProperty, value);
    }

    /// <summary>On while the scanner runs.</summary>
    public static readonly DependencyProperty PreviewPowerProperty = DependencyProperty.Register(
        nameof(PreviewPower),
        typeof(bool),
        typeof(CameraPreview),
        new PropertyMetadata(false, (sender, _) => ((CameraPreview)sender).Restart())
    );
    public bool PreviewPower
    {
        get => (bool)GetValue(PreviewPowerProperty);
        set => SetValue(PreviewPowerProperty, value);
    }

    private MediaCapture? capture;
    private MediaPlayerElement? player;
    private DisplayRequest? display;
    private int run;

    public CameraPreview()
    {
        IsTabStop = false;
        Loaded += (_, _) => Restart();
        Unloaded += (_, _) => Stop();
    }

    private async void Restart()
    {
        Stop();
        string id = VideoDeviceId;
        if (!IsLoaded || !PreviewPower || string.IsNullOrEmpty(id))
        {
            return;
        }
        int current = ++run;
        var starting = new MediaCapture();
        try
        {
            // The scanner has the camera, so this only listens in.
            await starting.InitializeAsync(
                new MediaCaptureInitializationSettings
                {
                    VideoDeviceId = id,
                    SharingMode = MediaCaptureSharingMode.SharedReadOnly,
                    StreamingCaptureMode = StreamingCaptureMode.Video,
                }
            );
            MediaFrameSource? source = starting
                .FrameSources.Values.Where(frames =>
                    frames.Info.SourceKind == MediaFrameSourceKind.Color
                )
                .OrderBy(frames =>
                    frames.Info.MediaStreamType == MediaStreamType.VideoPreview ? 0 : 1
                )
                .FirstOrDefault();
            if (current != run || source == null)
            {
                starting.Dispose();
                return;
            }
            capture = starting;
            player = new MediaPlayerElement
            {
                Source = MediaSource.CreateFromMediaFrameSource(source),
                AutoPlay = true,
            };
            Content = player;
            display = new DisplayRequest();
            display.RequestActive();
        }
        catch (Exception) // no access or no camera: the code can still be typed
        {
            if (capture != starting)
            {
                starting.Dispose();
            }
        }
    }

    private void Stop()
    {
        run++;
        Content = null;
        if (player != null)
        {
            (player.Source as IDisposable)?.Dispose();
            player.Source = null;
            player = null;
        }
        capture?.Dispose();
        capture = null;
        display?.RequestRelease();
        display = null;
    }
}
