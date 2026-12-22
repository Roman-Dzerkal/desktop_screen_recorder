import '../enums/recording_end_reason.dart';
import 'video_encoder_info.dart';

/// Information about a successfully finalized recording.
class RecordingResult {
  /// Absolute path of the saved MP4 file.
  final String path;

  /// Duration of the saved video timeline (not wall-clock time between
  /// start and stop).
  final Duration duration;

  /// Width of the video in pixels.
  final int width;

  /// Height of the video in pixels.
  final int height;

  /// Why the recording ended.
  final RecordingEndReason endReason;

  /// Path of the separate audio file (`AudioOptions.separateAudioPath`), or
  /// `null` if none was requested.
  final String? audioPath;

  /// The H.264 encoder that was used, or `null` if the platform does not
  /// report it.
  final VideoEncoderInfo? encoder;

  const RecordingResult({
    required this.path,
    required this.duration,
    required this.width,
    required this.height,
    this.endReason = RecordingEndReason.stopRequested,
    this.audioPath,
    this.encoder,
  });

  /// Builds a result from a map sent by the native side.
  ///
  /// Expected keys: `path` (String), `durationMicros`, `width`, `height`
  /// (int) and optionally `endReason`, `audioPath` (String) and `encoder` (Map,
  /// see [VideoEncoderInfo.fromMap]).
  factory RecordingResult.fromMap(Map<Object?, Object?> map) {
    return RecordingResult(
      path: map['path']! as String,
      duration: Duration(microseconds: map['durationMicros']! as int),
      width: map['width']! as int,
      height: map['height']! as int,
      endReason: RecordingEndReason.fromName(map['endReason'] as String?),
      audioPath: map['audioPath'] as String?,
      encoder: switch (map['encoder']) {
        final Map<Object?, Object?> encoder => VideoEncoderInfo.fromMap(encoder),
        _ => null,
      },
    );
  }

  @override
  bool operator ==(Object other) =>
      other is RecordingResult &&
      other.path == path &&
      other.duration == duration &&
      other.width == width &&
      other.height == height &&
      other.endReason == endReason &&
      other.audioPath == audioPath &&
      other.encoder == encoder;

  @override
  int get hashCode => Object.hash(path, duration, width, height, endReason, audioPath, encoder);

  @override
  String toString() =>
      'RecordingResult(path: $path, duration: $duration, ${width}x$height, ${endReason.name}${audioPath == null ? '' : ', audio: $audioPath'}${encoder == null ? '' : ', $encoder'})';
}
