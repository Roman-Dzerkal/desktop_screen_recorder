import '../exceptions/recorder_exception.dart';
import '../models/capture_source.dart';

/// Checks a [CaptureSource] before it reaches the platform.
///
/// Throws [RecorderException]. Checks that need the OS (whether the monitor
/// or window exists, whether the region fits the monitor) are done by the
/// platform.
void validateCaptureSource(CaptureSource source) {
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
    case SystemPickerSource():
      break; // Nothing to check.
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

/// The lowercase extension of [path] including the dot, or `''`.
String fileExtension(String path) {
  final name = path.split(RegExp(r'[\\/]')).last;
  final dot = name.lastIndexOf('.');
  return dot < 0 ? '' : name.substring(dot).toLowerCase();
}
