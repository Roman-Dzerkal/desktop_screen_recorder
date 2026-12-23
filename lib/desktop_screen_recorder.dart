import 'desktop_screen_recorder_platform_interface.dart';
import 'src/enums/recording_state.dart';
import 'src/exceptions/recorder_exception.dart';
import 'src/models/audio_device.dart';
import 'src/models/desktop_window.dart';
import 'src/models/monitor.dart';
import 'src/models/recorder_capabilities.dart';
import 'src/models/recording_options.dart';
import 'src/models/recording_result.dart';
import 'src/models/screenshot.dart';
import 'src/models/screenshot_options.dart';
import 'src/validation/recording_options_validator.dart';
import 'src/validation/screenshot_options_validator.dart';

export 'src/enums/image_format.dart';
export 'src/enums/recording_end_reason.dart';
export 'src/enums/recording_state.dart';
export 'src/enums/video_quality.dart';
export 'src/enums/video_resolution.dart';
export 'src/exceptions/recorder_exception.dart';
export 'src/models/audio_device.dart';
export 'src/models/audio_options.dart';
export 'src/models/capture_source.dart';
export 'src/models/desktop_window.dart';
export 'src/models/monitor.dart';
export 'src/models/recorder_capabilities.dart';
export 'src/models/recording_options.dart';
export 'src/models/recording_result.dart';
export 'src/models/screenshot.dart';
export 'src/models/screenshot_destination.dart';
export 'src/models/screenshot_options.dart';
export 'src/models/video_encoder_info.dart';

/// Records the screen into an MP4 (H.264) file.
///
/// Only one recording session can be active per process.
class DesktopScreenRecorder {
  static DesktopScreenRecorderPlatform get _platform => DesktopScreenRecorderPlatform.instance;

  /// What the recorder can do on this system, to decide which choices to offer
  /// to the user. The answer does not change while the app runs.
  Future<RecorderCapabilities> getCapabilities() => _platform.getCapabilities();

  /// Whether the app may record the screen. Asks nothing of the user.
  ///
  /// On macOS this is the Screen Recording permission in System Settings >
  /// Privacy & Security; without it, recordings and screenshots of monitors,
  /// windows and regions fail. `SystemPickerSource` needs no permission. On
  /// Windows and Linux there is no such permission and the answer is always
  /// `true`.
  Future<bool> hasScreenRecordingPermission() => _platform.hasScreenRecordingPermission();

  /// Asks the user for the permission of [hasScreenRecordingPermission] and
  /// returns whether the app has it now.
  ///
  /// macOS shows its dialog only the first time an app asks; afterwards this
  /// only checks. The dialog sends the user to System Settings, so the answer
  /// is usually `false` at first: check again later with
  /// [hasScreenRecordingPermission]. Some apps must be restarted before the
  /// permission takes effect.
  Future<bool> requestScreenRecordingPermission() =>
      _platform.requestScreenRecordingPermission();

  /// Monitors that can be recorded, primary first. Pass a [Monitor.id] to
  /// `MonitorSource` or `RegionSource`.
  ///
  /// Throws [RecorderException] with [RecorderErrorCode.unsupportedPlatform]
  /// where [RecorderCapabilities.monitors] is `false`.
  Future<List<Monitor>> getMonitors() => _platform.getMonitors();

  /// Top-level windows that can be recorded. Pass a [DesktopWindow.id] to
  /// `WindowSource`.
  ///
  /// Throws [RecorderException] with [RecorderErrorCode.unsupportedPlatform]
  /// where [RecorderCapabilities.windows] is `false`.
  Future<List<DesktopWindow>> getWindows() => _platform.getWindows();

  /// Microphones and other audio input devices, the default one first. Pass
  /// an [AudioDevice.id] to `MicrophoneSource.device`.
  Future<List<AudioDevice>> getAudioDevices() => _platform.getAudioDevices();

  /// Starts a recording described by [options].
  ///
  /// Completes once the recording is running. Throws [RecorderException] on
  /// failure, e.g. with [RecorderErrorCode.invalidOutputPath] or
  /// [RecorderErrorCode.invalidFps] for invalid options,
  /// [RecorderErrorCode.monitorNotFound], [RecorderErrorCode.windowNotFound]
  /// or [RecorderErrorCode.invalidRegion] for a source that cannot be
  /// recorded, [RecorderErrorCode.audioDeviceNotFound] or
  /// [RecorderErrorCode.audioUnavailable] for audio that cannot be recorded,
  /// [RecorderErrorCode.selectionCancelled] if the user closed the dialog of
  /// the system, or [RecorderErrorCode.alreadyRecording] if a recording is active.
  Future<void> startRecording(RecordingOptions options) async {
    validateRecordingOptions(options);
    await _platform.startRecording(options);
  }

  /// Pauses the active recording. Nothing is written until
  /// [resumeRecording], and the paused time is left out of the file, so the
  /// video and audio continue seamlessly.
  ///
  /// Throws [RecorderException] with [RecorderErrorCode.notRecording] if no
  /// recording is running (including one that is already paused).
  Future<void> pauseRecording() => _platform.pauseRecording();

  /// Resumes a paused recording.
  ///
  /// Throws [RecorderException] with [RecorderErrorCode.notPaused] if the
  /// recording is not paused.
  Future<void> resumeRecording() => _platform.resumeRecording();

  /// Stops the active recording and returns the finalized file.
  ///
  /// A paused recording can be stopped directly.
  ///
  /// Completes only after the MP4 file is finalized. Throws
  /// [RecorderException] with [RecorderErrorCode.notRecording] if nothing is
  /// being recorded, including when the recording already finished because
  /// its source was closed; that result arrives on [finishedRecordings].
  Future<RecordingResult> stopRecording() => _platform.stopRecording();

  /// Takes a screenshot described by [options] and saves it to a file or
  /// puts it on the clipboard.
  ///
  /// Throws [RecorderException], e.g. with
  /// [RecorderErrorCode.invalidImageFormat] for a format that does not match
  /// the file extension, the same source errors as [startRecording], or
  /// [RecorderErrorCode.alreadyRecording] while a recording is active or
  /// paused: stop it first.
  Future<Screenshot> takeScreenshot(ScreenshotOptions options) async {
    validateScreenshotOptions(options);
    return _platform.takeScreenshot(options);
  }

  /// Current recorder state.
  Future<RecordingState> getState() => _platform.getState();

  /// Broadcast stream of state changes. Errors are [RecorderException]s.
  Stream<RecordingState> get states => _platform.states;

  /// Broadcast stream of every finalized recording, whether it was stopped
  /// with [stopRecording] or finished because its source was closed (see
  /// [RecordingResult.endReason]).
  Stream<RecordingResult> get finishedRecordings => _platform.finishedRecordings;
}
