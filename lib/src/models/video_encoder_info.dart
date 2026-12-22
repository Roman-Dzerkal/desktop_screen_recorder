/// The H.264 encoder a recording really used.
///
/// With `RecordingOptions.hardwareEncoder` the plugin tries the GPU's
/// hardware encoder and falls back to the software one when it cannot be
/// used; [isHardware] tells which one it was.
class VideoEncoderInfo {
  /// Whether the GPU's hardware encoder was used.
  final bool isHardware;

  /// Name of the encoder, e.g. `NVIDIA H.264 Encoder MFT`, or `null` if the
  /// platform does not report it.
  final String? name;

  const VideoEncoderInfo({required this.isHardware, this.name});

  /// Builds the info from a map sent by the native side: `hardware` (bool)
  /// and optionally `name` (String).
  factory VideoEncoderInfo.fromMap(Map<Object?, Object?> map) {
    return VideoEncoderInfo(
      isHardware: map['hardware'] as bool? ?? false,
      name: map['name'] as String?,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is VideoEncoderInfo && other.isHardware == isHardware && other.name == name;

  @override
  int get hashCode => Object.hash(isHardware, name);

  @override
  String toString() =>
      'VideoEncoderInfo(${isHardware ? 'hardware' : 'software'}${name == null ? '' : ', $name'})';
}
