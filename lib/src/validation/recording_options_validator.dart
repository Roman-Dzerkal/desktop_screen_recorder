import '../exceptions/recorder_exception.dart';
import '../models/recording_options.dart';

/// Checks [RecordingOptions] before they reach the platform.
///
/// Throws [RecorderException] for the first invalid field.
void validateRecordingOptions(RecordingOptions options) {
  final path = options.outputPath;
  if (path.trim().isEmpty || !path.toLowerCase().endsWith('.mp4')) {
    throw RecorderException(
      RecorderErrorCode.invalidOutputPath,
      'Output path must be a non-empty path to an .mp4 file: "$path".',
    );
  }
  if (!RecordingOptions.supportedFps.contains(options.fps)) {
    throw RecorderException(
      RecorderErrorCode.invalidFps,
      'FPS ${options.fps} is not supported. '
      'Use one of ${RecordingOptions.supportedFps}.',
    );
  }
  final monitorId = options.monitorId;
  if (monitorId != null && monitorId.trim().isEmpty) {
    throw const RecorderException(
      RecorderErrorCode.monitorNotFound,
      'Monitor id must not be empty. Use null for the primary monitor.',
    );
  }
}
