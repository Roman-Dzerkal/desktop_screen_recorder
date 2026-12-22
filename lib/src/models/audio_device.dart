/// A microphone or other audio input device.
class AudioDevice {
  /// Identifier to pass to `MicrophoneSource.device`. Stays the same while
  /// the device is connected.
  final String id;

  /// Human-readable name, e.g. `Microphone (USB Audio)`.
  final String name;

  /// Whether this is the default input device of the system.
  final bool isDefault;

  const AudioDevice({required this.id, required this.name, required this.isDefault});

  /// Builds a device from a map returned by the native `getAudioDevices`.
  ///
  /// Expected keys: `id`, `name` (String), `isDefault` (bool).
  factory AudioDevice.fromMap(Map<Object?, Object?> map) {
    return AudioDevice(
      id: map['id']! as String,
      name: map['name'] as String? ?? '',
      isDefault: map['isDefault'] as bool? ?? false,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is AudioDevice && other.id == id && other.name == name && other.isDefault == isDefault;

  @override
  int get hashCode => Object.hash(id, name, isDefault);

  @override
  String toString() => 'AudioDevice($id, "$name"${isDefault ? ', default' : ''})';
}
