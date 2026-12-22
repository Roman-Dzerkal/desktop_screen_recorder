import '../exceptions/recorder_exception.dart';
import '../models/screenshot_destination.dart';
import '../models/screenshot_options.dart';
import 'capture_source_validator.dart';

/// Checks [ScreenshotOptions] before they reach the platform.
///
/// Throws [RecorderException] for the first invalid field.
void validateScreenshotOptions(ScreenshotOptions options) {
  validateCaptureSource(options.source);
  if (options.quality < 1 || options.quality > 100) {
    throw RecorderException(
      RecorderErrorCode.invalidImageFormat,
      'Quality must be between 1 and 100: ${options.quality}.',
    );
  }
  switch (options.destination) {
    case FileDestination(:final path):
      if (path.trim().isEmpty) {
        throw const RecorderException(
          RecorderErrorCode.invalidOutputPath,
          'Screenshot path must not be empty.',
        );
      }
      final extension = fileExtension(path);
      if (!options.format.extensions.contains(extension)) {
        throw RecorderException(
          RecorderErrorCode.invalidImageFormat,
          'The extension of "$path" does not match ${options.format.name}: '
          'use ${options.format.extensions.join(' or ')}.',
        );
      }
    case ClipboardDestination():
      break;
  }
}
