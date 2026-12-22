/// The microphone to record.
class MicrophoneSource {
  /// `AudioDevice.id` of the microphone, or `null` for the system default.
  final String? deviceId;

  /// The default input device of the system.
  const MicrophoneSource.defaultDevice() : deviceId = null;

  /// The device with [deviceId] from `DesktopScreenRecorder.getAudioDevices`.
  const MicrophoneSource.device(String this.deviceId);

  /// Serializes the microphone for the platform channel.
  Map<String, Object?> toMap() => {'deviceId': deviceId};

  @override
  bool operator ==(Object other) => other is MicrophoneSource && other.deviceId == deviceId;

  @override
  int get hashCode => Object.hash(MicrophoneSource, deviceId);

  @override
  String toString() => 'MicrophoneSource(${deviceId ?? 'default'})';
}

/// What audio to record with the video. Pass it as `RecordingOptions.audio`.
///
/// System audio and the microphone are mixed into one AAC track of the MP4
/// file. At least one of them must be enabled.
class AudioOptions {
  /// Accepted extensions of [separateAudioPath]: `.m4a` (AAC) or `.wav`
  /// (uncompressed PCM).
  static const Set<String> separateAudioExtensions = {'.m4a', '.wav'};

  /// Whether to record what plays on the default output device (speakers or
  /// headphones).
  final bool systemAudio;

  /// The microphone to record, or `null` for none.
  final MicrophoneSource? microphone;

  /// If set, the mixed audio track is also saved to this file. The format
  /// follows the extension, one of [separateAudioExtensions]. Its folder must
  /// exist.
  final String? separateAudioPath;

  const AudioOptions({this.systemAudio = false, this.microphone, this.separateAudioPath});

  /// Serializes the options for the platform channel.
  Map<String, Object?> toMap() => {
        'systemAudio': systemAudio,
        'microphone': microphone?.toMap(),
        'separateAudioPath': separateAudioPath,
      };

  @override
  bool operator ==(Object other) =>
      other is AudioOptions &&
      other.systemAudio == systemAudio &&
      other.microphone == microphone &&
      other.separateAudioPath == separateAudioPath;

  @override
  int get hashCode => Object.hash(systemAudio, microphone, separateAudioPath);

  @override
  String toString() => 'AudioOptions(systemAudio: $systemAudio, microphone: $microphone, '
      'separateAudioPath: $separateAudioPath)';
}
