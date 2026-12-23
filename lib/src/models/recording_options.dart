import '../enums/video_quality.dart';
import '../enums/video_resolution.dart';
import 'audio_options.dart';
import 'capture_source.dart';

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

  /// What to record. Defaults to the primary monitor.
  CaptureSource get source => _source ?? MonitorSource(monitorId: _legacyMonitorId);

  final CaptureSource? _source;
  final String? _legacyMonitorId;

  /// Whether the mouse cursor is drawn into the video.
  final bool showCursor;

  /// Whether Windows draws the yellow capture border around the recorded
  /// display or window.
  ///
  /// Only Windows 11 can hide the border; elsewhere `false` is ignored. Linux
  /// never draws one.
  final bool showBorder;

  /// Quality preset that determines the bitrate.
  final VideoQuality quality;

  /// Upper limit for the video size; the content is scaled down to fit.
  final VideoResolution resolution;

  /// Audio to record with the video, or `null` for a silent video.
  final AudioOptions? audio;

  /// Whether to encode on the GPU's hardware H.264 encoder.
  ///
  /// Frames then stay on the GPU from capture to encoder, which cuts CPU
  /// usage several times. If the GPU has no usable hardware encoder the
  /// software one is used; [RecordingResult.encoder] tells which one was.
  /// Tested on NVIDIA; AMD and Intel encoders go through the same Windows
  /// interface. Off by default.
  final bool hardwareEncoder;

  /// Creates options that record [source], or the monitor [monitorId] if no
  /// source is given. Pass at most one of them.
  const RecordingOptions({
    required this.outputPath,
    this.fps = 30,
    CaptureSource? source,
    @Deprecated('Use source: MonitorSource(monitorId: ...) instead. Will be removed in 2.0.0.')
    String? monitorId,
    this.showCursor = true,
    this.showBorder = true,
    this.quality = VideoQuality.medium,
    this.resolution = VideoResolution.original,
    this.audio,
    this.hardwareEncoder = false,
  })  : assert(source == null || monitorId == null, 'Pass either source or monitorId, not both.'),
        _source = source,
        _legacyMonitorId = monitorId;

  /// `Monitor.id` of the recorded display, or `null` for the primary monitor
  /// or a source that is not a monitor.
  @Deprecated('Use source instead. Will be removed in 2.0.0.')
  String? get monitorId => switch (source) {
        MonitorSource(:final monitorId) => monitorId,
        _ => null,
      };

  /// Returns a copy with the given fields replaced. [audio] cannot be reset to
  /// `null` here; create new options instead.
  RecordingOptions copyWith({
    String? outputPath,
    int? fps,
    CaptureSource? source,
    bool? showCursor,
    bool? showBorder,
    VideoQuality? quality,
    VideoResolution? resolution,
    AudioOptions? audio,
    bool? hardwareEncoder,
  }) {
    return RecordingOptions(
      outputPath: outputPath ?? this.outputPath,
      fps: fps ?? this.fps,
      source: source ?? this.source,
      showCursor: showCursor ?? this.showCursor,
      showBorder: showBorder ?? this.showBorder,
      quality: quality ?? this.quality,
      resolution: resolution ?? this.resolution,
      audio: audio ?? this.audio,
      hardwareEncoder: hardwareEncoder ?? this.hardwareEncoder,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is RecordingOptions &&
      other.outputPath == outputPath &&
      other.fps == fps &&
      other.source == source &&
      other.showCursor == showCursor &&
      other.showBorder == showBorder &&
      other.quality == quality &&
      other.resolution == resolution &&
      other.audio == audio &&
      other.hardwareEncoder == hardwareEncoder;

  @override
  int get hashCode => Object.hash(
      outputPath, fps, source, showCursor, showBorder, quality, resolution, audio, hardwareEncoder);

  @override
  String toString() => 'RecordingOptions(outputPath: $outputPath, fps: $fps, '
      'source: $source, showCursor: $showCursor, '
      'showBorder: $showBorder, quality: ${quality.name}, '
      'resolution: ${resolution.name}, audio: $audio, hardwareEncoder: $hardwareEncoder)';
}
