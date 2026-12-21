import '../enums/video_quality.dart';

/// Settings of one recording, passed to
/// `DesktopScreenRecorder.startRecording`.
class RecordingOptions {
  /// Target frame rates accepted in [fps].
  static const Set<int> supportedFps = {15, 24, 30, 60};

  /// Path of the output `.mp4` file. Its folder must exist.
  final String outputPath;

  /// Target frame rate of the output video, one of [supportedFps].
  ///
  /// The video has a constant frame rate; it is not a guarantee of unique
  /// captured frames.
  final int fps;

  /// `Monitor.id` of the display to record, or `null` for the primary
  /// monitor.
  final String? monitorId;

  /// Whether the mouse cursor is drawn into the video.
  final bool showCursor;

  /// Whether Windows draws the yellow capture border around the recorded
  /// display.
  ///
  /// Only Windows 11 can hide the border; elsewhere `false` is ignored.
  final bool showBorder;

  /// Quality preset that determines the bitrate.
  final VideoQuality quality;

  /// Whether to try a hardware H.264 encoder before the software one.
  ///
  /// Lowers CPU usage, but some GPU drivers leak OS handles on every
  /// recording, so it is off by default.
  final bool hardwareEncoder;

  const RecordingOptions({
    required this.outputPath,
    this.fps = 30,
    this.monitorId,
    this.showCursor = true,
    this.showBorder = true,
    this.quality = VideoQuality.medium,
    this.hardwareEncoder = false,
  });

  /// Returns a copy with the given fields replaced.
  ///
  /// [monitorId] cannot be reset to `null` here; create new options instead.
  RecordingOptions copyWith({
    String? outputPath,
    int? fps,
    String? monitorId,
    bool? showCursor,
    bool? showBorder,
    VideoQuality? quality,
    bool? hardwareEncoder,
  }) {
    return RecordingOptions(
      outputPath: outputPath ?? this.outputPath,
      fps: fps ?? this.fps,
      monitorId: monitorId ?? this.monitorId,
      showCursor: showCursor ?? this.showCursor,
      showBorder: showBorder ?? this.showBorder,
      quality: quality ?? this.quality,
      hardwareEncoder: hardwareEncoder ?? this.hardwareEncoder,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is RecordingOptions &&
      other.outputPath == outputPath &&
      other.fps == fps &&
      other.monitorId == monitorId &&
      other.showCursor == showCursor &&
      other.showBorder == showBorder &&
      other.quality == quality &&
      other.hardwareEncoder == hardwareEncoder;

  @override
  int get hashCode =>
      Object.hash(outputPath, fps, monitorId, showCursor, showBorder, quality, hardwareEncoder);

  @override
  String toString() => 'RecordingOptions(outputPath: $outputPath, fps: $fps, '
      'monitorId: $monitorId, showCursor: $showCursor, '
      'showBorder: $showBorder, quality: ${quality.name}, '
      'hardwareEncoder: $hardwareEncoder)';
}
