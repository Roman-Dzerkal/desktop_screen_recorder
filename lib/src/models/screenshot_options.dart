import '../enums/image_format.dart';
import '../enums/video_resolution.dart';
import 'capture_source.dart';
import 'screenshot_destination.dart';

/// Settings of one screenshot, passed to
/// `DesktopScreenRecorder.takeScreenshot`.
class ScreenshotOptions {
  /// Where the image goes.
  final ScreenshotDestination destination;

  /// What to capture. Defaults to the primary monitor.
  final CaptureSource source;

  /// File format. Applies to [FileDestination] only.
  final ImageFormat format;

  /// Quality from 1 to 100 for [ImageFormat.jpeg] and [ImageFormat.webp];
  /// ignored for PNG.
  final int quality;

  /// Whether the mouse cursor is drawn into the image.
  final bool showCursor;

  /// Upper limit for the image size; the content is scaled down to fit.
  final VideoResolution resolution;

  const ScreenshotOptions({
    required this.destination,
    this.source = const MonitorSource(),
    this.format = ImageFormat.png,
    this.quality = 90,
    this.showCursor = true,
    this.resolution = VideoResolution.original,
  });

  /// Returns a copy with the given fields replaced.
  ScreenshotOptions copyWith({
    ScreenshotDestination? destination,
    CaptureSource? source,
    ImageFormat? format,
    int? quality,
    bool? showCursor,
    VideoResolution? resolution,
  }) {
    return ScreenshotOptions(
      destination: destination ?? this.destination,
      source: source ?? this.source,
      format: format ?? this.format,
      quality: quality ?? this.quality,
      showCursor: showCursor ?? this.showCursor,
      resolution: resolution ?? this.resolution,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is ScreenshotOptions &&
      other.destination == destination &&
      other.source == source &&
      other.format == format &&
      other.quality == quality &&
      other.showCursor == showCursor &&
      other.resolution == resolution;

  @override
  int get hashCode => Object.hash(destination, source, format, quality, showCursor, resolution);

  @override
  String toString() => 'ScreenshotOptions(destination: $destination, source: $source, '
      'format: ${format.name}, quality: $quality, showCursor: $showCursor, '
      'resolution: ${resolution.name})';
}
