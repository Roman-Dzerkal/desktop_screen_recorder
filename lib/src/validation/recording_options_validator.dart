import '../exceptions/recorder_exception.dart';
import '../models/capture_source.dart';
import '../models/recording_options.dart';

/// Checks [RecordingOptions] before they reach the platform.
///
/// Throws [RecorderException] for the first invalid field. Checks that need
/// the OS (whether the monitor or window exists, whether the region fits the
/// monitor) are done by the platform.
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
  _validateSource(options.source);
}

void _validateSource(CaptureSource source) {
  switch (source) {
    case MonitorSource(:final monitorId):
      _validateMonitorId(monitorId);
    case WindowSource(:final windowId):
      if (windowId == 0) {
        throw const RecorderException(
          RecorderErrorCode.windowNotFound,
          'Window id must not be 0. Use a DesktopWindow.id from getWindows().',
        );
      }
    case RegionSource(:final monitorId, :final x, :final y, :final width, :final height):
      _validateMonitorId(monitorId);
      if (x < 0 || y < 0 || width < 2 || height < 2) {
        throw RecorderException(
          RecorderErrorCode.invalidRegion,
          'Region ${width}x$height at ($x, $y) is invalid: x and y must not be '
          'negative and the size must be at least 2x2 pixels.',
        );
      }
  }
}

void _validateMonitorId(String? monitorId) {
  if (monitorId != null && monitorId.trim().isEmpty) {
    throw const RecorderException(
      RecorderErrorCode.monitorNotFound,
      'Monitor id must not be empty. Use null for the primary monitor.',
    );
  }
}
