import 'package:flutter/services.dart';

/// Error codes shared by the Dart layer and all native implementations.
///
/// Native code reports errors as `PlatformException` whose `code` equals
/// one of these names.
enum RecorderErrorCode {
  /// The OS or a required API is not supported.
  unsupportedPlatform,

  /// Screen capture could not be initialized.
  captureUnavailable,

  /// The H.264 encoder could not be created.
  encoderUnavailable,

  /// The output path is invalid.
  invalidOutputPath,

  /// The output file cannot be written.
  fileAccessDenied,

  /// A recording is already in progress.
  alreadyRecording,

  /// There is no active recording.
  notRecording,

  /// The requested FPS is not supported.
  invalidFps,

  /// Recording failed while in progress.
  recordingFailed,

  /// The MP4 file could not be finalized.
  finalizationFailed,

  /// The requested monitor does not exist, e.g. it was disconnected.
  monitorNotFound,

  /// The requested window does not exist, e.g. it was closed, or it cannot
  /// be captured.
  windowNotFound,

  /// The requested region is empty or does not fit inside its monitor.
  invalidRegion,

  /// The requested microphone does not exist, e.g. it was unplugged.
  audioDeviceNotFound,

  /// Audio cannot be recorded: no audio source is selected, or the audio
  /// device or encoder failed.
  audioUnavailable,

  /// `resumeRecording` was called while the recording is not paused.
  notPaused,

  /// The image format, its quality or the file extension is invalid.
  invalidImageFormat,

  /// The user closed the dialog of the system without choosing what to
  /// record. Not a failure: the recorder is idle again.
  selectionCancelled,

  /// The system does not allow the app to record the screen. On macOS the
  /// user grants the Screen Recording permission in System Settings; see
  /// `DesktopScreenRecorder.requestScreenRecordingPermission`.
  permissionDenied,

  /// A code not known to this version of the plugin.
  unknown;

  static RecorderErrorCode fromName(String name) {
    for (final code in values) {
      if (code.name == name) return code;
    }
    return unknown;
  }
}

/// Exception thrown by `DesktopScreenRecorder` operations.
class RecorderException implements Exception {
  final RecorderErrorCode code;
  final String message;

  /// Optional diagnostic data, e.g. `{'hresult': 0x80070005}` on Windows.
  final Object? details;

  const RecorderException(this.code, this.message, [this.details]);

  /// Converts a native `PlatformException` into a [RecorderException].
  factory RecorderException.fromPlatformException(PlatformException e) {
    return RecorderException(
      RecorderErrorCode.fromName(e.code),
      e.message ?? e.code,
      e.details,
    );
  }

  @override
  String toString() {
    final buffer = StringBuffer('RecorderException(${code.name}): $message');
    if (details != null) buffer.write(' [$details]');
    return buffer.toString();
  }
}
