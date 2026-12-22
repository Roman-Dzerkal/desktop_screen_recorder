/// What the recorder can do on this system.
///
/// Use it to decide which choices to offer to the user. For example, in a
/// Wayland session on Linux an app cannot list monitors and windows: there the
/// user chooses in a system dialog, see `SystemPickerSource`.
class RecorderCapabilities {
  /// Whether `getMonitors()` works and a `MonitorSource` with an id can be
  /// recorded.
  ///
  /// `MonitorSource()` without an id is always accepted; where this is `false`
  /// it opens the system dialog.
  final bool monitors;

  /// Whether `getWindows()` works and a `WindowSource` can be recorded.
  final bool windows;

  /// Whether a `RegionSource` can be recorded. Where [monitors] is `false`,
  /// its monitor is chosen in the system dialog.
  final bool regions;

  /// Whether a `SystemPickerSource` can be recorded.
  final bool systemPicker;

  /// Whether `getAudioDevices()` works and a recording can have audio.
  final bool audio;

  /// Whether `takeScreenshot()` works.
  final bool screenshots;

  /// Whether `RecordingOptions.hardwareEncoder` has an effect. Does not tell
  /// whether this computer has a hardware encoder.
  final bool hardwareEncoder;

  const RecorderCapabilities({
    this.monitors = false,
    this.windows = false,
    this.regions = false,
    this.systemPicker = false,
    this.audio = false,
    this.screenshots = false,
    this.hardwareEncoder = false,
  });

  /// Builds capabilities from a map returned by the native
  /// `getCapabilities`. An absent key means `false`.
  factory RecorderCapabilities.fromMap(Map<Object?, Object?> map) {
    bool has(String key) => map[key] as bool? ?? false;
    return RecorderCapabilities(
      monitors: has('monitors'),
      windows: has('windows'),
      regions: has('regions'),
      systemPicker: has('systemPicker'),
      audio: has('audio'),
      screenshots: has('screenshots'),
      hardwareEncoder: has('hardwareEncoder'),
    );
  }

  Map<String, bool> _toMap() => {
        'monitors': monitors,
        'windows': windows,
        'regions': regions,
        'systemPicker': systemPicker,
        'audio': audio,
        'screenshots': screenshots,
        'hardwareEncoder': hardwareEncoder,
      };

  @override
  bool operator ==(Object other) =>
      other is RecorderCapabilities &&
      other.monitors == monitors &&
      other.windows == windows &&
      other.regions == regions &&
      other.systemPicker == systemPicker &&
      other.audio == audio &&
      other.screenshots == screenshots &&
      other.hardwareEncoder == hardwareEncoder;

  @override
  int get hashCode =>
      Object.hash(monitors, windows, regions, systemPicker, audio, screenshots, hardwareEncoder);

  @override
  String toString() {
    final supported = [
      for (final MapEntry(:key, :value) in _toMap().entries)
        if (value) key,
    ];
    return 'RecorderCapabilities(${supported.join(', ')})';
  }
}
