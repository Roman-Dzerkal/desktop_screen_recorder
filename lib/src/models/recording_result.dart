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

  const RecordingResult({
    required this.path,
    required this.duration,
    required this.width,
    required this.height,
  });

  /// Builds a result from the map returned by the native `stopRecording`.
  ///
  /// Expected keys: `path` (String), `durationMicros`, `width`, `height` (int).
  factory RecordingResult.fromMap(Map<Object?, Object?> map) {
    return RecordingResult(
      path: map['path']! as String,
      duration: Duration(microseconds: map['durationMicros']! as int),
      width: map['width']! as int,
      height: map['height']! as int,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is RecordingResult &&
      other.path == path &&
      other.duration == duration &&
      other.width == width &&
      other.height == height;

  @override
  int get hashCode => Object.hash(path, duration, width, height);

  @override
  String toString() =>
      'RecordingResult(path: $path, duration: $duration, ${width}x$height)';
}
