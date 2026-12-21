import 'desktop_screen_recorder_platform_interface.dart';
import 'src/enums/recording_state.dart';
import 'src/exceptions/recorder_exception.dart';
import 'src/models/recording_result.dart';

export 'src/enums/recording_state.dart';
export 'src/exceptions/recorder_exception.dart';
export 'src/models/recording_result.dart';

/// Records the screen into an MP4 (H.264) file.
///
/// Only one recording session can be active per process.
class DesktopScreenRecorder {
  /// Target frame rates accepted by [startRecording].
  static const Set<int> supportedFps = {15, 24, 30, 60};

  static DesktopScreenRecorderPlatform get _platform => DesktopScreenRecorderPlatform.instance;

  Future<String?> getPlatformVersion() {
    return _platform.getPlatformVersion();
  }

  /// Starts recording the primary monitor into [outputPath] (`.mp4`).
  ///
  /// [fps] is the target frame rate of the output video, one of
  /// [supportedFps]. It is not a guarantee of unique captured frames.
  ///
  /// Throws [RecorderException] on failure, e.g. with
  /// [RecorderErrorCode.alreadyRecording] if a recording is active.
  Future<void> startRecording({required String outputPath, int fps = 30}) async {
    if (outputPath.trim().isEmpty || !outputPath.toLowerCase().endsWith('.mp4')) {
      throw RecorderException(
        RecorderErrorCode.invalidOutputPath,
        'Output path must be a non-empty path to an .mp4 file: "$outputPath".',
      );
    }
    if (!supportedFps.contains(fps)) {
      throw RecorderException(
        RecorderErrorCode.invalidFps,
        'FPS $fps is not supported. Use one of $supportedFps.',
      );
    }
    await _platform.startRecording(outputPath: outputPath, fps: fps);
  }

  /// Stops the active recording and returns the finalized file.
  ///
  /// Completes only after the MP4 file is finalized. Throws
  /// [RecorderException] with [RecorderErrorCode.notRecording] if nothing is
  /// being recorded.
  Future<RecordingResult> stopRecording() => _platform.stopRecording();

  /// Current recorder state.
  Future<RecordingState> getState() => _platform.getState();

  /// Broadcast stream of state changes. Errors are [RecorderException]s.
  Stream<RecordingState> get states => _platform.states;
}
