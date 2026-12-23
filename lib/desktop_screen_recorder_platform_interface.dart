import 'package:plugin_platform_interface/plugin_platform_interface.dart';

import 'desktop_screen_recorder_method_channel.dart';
import 'src/enums/recording_state.dart';
import 'src/models/audio_device.dart';
import 'src/models/desktop_window.dart';
import 'src/models/monitor.dart';
import 'src/models/recorder_capabilities.dart';
import 'src/models/recording_options.dart';
import 'src/models/recording_result.dart';
import 'src/models/screenshot.dart';
import 'src/models/screenshot_options.dart';

abstract class DesktopScreenRecorderPlatform extends PlatformInterface {
  /// Constructs a DesktopScreenRecorderPlatform.
  DesktopScreenRecorderPlatform() : super(token: _token);

  static final Object _token = Object();

  static DesktopScreenRecorderPlatform _instance = MethodChannelDesktopScreenRecorder();

  /// The default instance of [DesktopScreenRecorderPlatform] to use.
  ///
  /// Defaults to [MethodChannelDesktopScreenRecorder].
  static DesktopScreenRecorderPlatform get instance => _instance;

  /// Platform-specific implementations should set this with their own
  /// platform-specific class that extends [DesktopScreenRecorderPlatform] when
  /// they register themselves.
  static set instance(DesktopScreenRecorderPlatform instance) {
    PlatformInterface.verifyToken(instance, _token);
    _instance = instance;
  }

  /// Returns what the recorder can do on this system.
  Future<RecorderCapabilities> getCapabilities() {
    throw UnimplementedError('getCapabilities() has not been implemented.');
  }

  /// Whether the app may record the screen. Asks nothing of the user.
  Future<bool> hasScreenRecordingPermission() {
    throw UnimplementedError('hasScreenRecordingPermission() has not been implemented.');
  }

  /// Like [hasScreenRecordingPermission], but asks the user for the permission
  /// first if the app has never asked.
  Future<bool> requestScreenRecordingPermission() {
    throw UnimplementedError('requestScreenRecordingPermission() has not been implemented.');
  }

  /// Returns the monitors that can be recorded.
  Future<List<Monitor>> getMonitors() {
    throw UnimplementedError('getMonitors() has not been implemented.');
  }

  /// Returns the top-level windows that can be recorded.
  Future<List<DesktopWindow>> getWindows() {
    throw UnimplementedError('getWindows() has not been implemented.');
  }

  /// Returns the audio input devices, the default one first.
  Future<List<AudioDevice>> getAudioDevices() {
    throw UnimplementedError('getAudioDevices() has not been implemented.');
  }

  /// Starts recording into an MP4 file as described by [options], which have
  /// already been validated.
  ///
  /// Completes when the session has entered [RecordingState.recording].
  Future<void> startRecording(RecordingOptions options) {
    throw UnimplementedError('startRecording() has not been implemented.');
  }

  /// Pauses the active recording.
  Future<void> pauseRecording() {
    throw UnimplementedError('pauseRecording() has not been implemented.');
  }

  /// Resumes a paused recording.
  Future<void> resumeRecording() {
    throw UnimplementedError('resumeRecording() has not been implemented.');
  }

  /// Stops the active recording. Completes only after the file is finalized.
  Future<RecordingResult> stopRecording() {
    throw UnimplementedError('stopRecording() has not been implemented.');
  }

  /// Takes a screenshot as described by [options], which have already been
  /// validated.
  Future<Screenshot> takeScreenshot(ScreenshotOptions options) {
    throw UnimplementedError('takeScreenshot() has not been implemented.');
  }

  /// Returns the current state without waiting for the next event.
  Future<RecordingState> getState() {
    throw UnimplementedError('getState() has not been implemented.');
  }

  /// Broadcast stream of state changes.
  Stream<RecordingState> get states {
    throw UnimplementedError('states has not been implemented.');
  }

  /// Broadcast stream of every finalized recording, including recordings
  /// that finished because their source was closed.
  Stream<RecordingResult> get finishedRecordings {
    throw UnimplementedError('finishedRecordings has not been implemented.');
  }
}
