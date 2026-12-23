/// What a recording captures: a monitor, a window, a region of a monitor, or
/// what the user chooses in the dialog of the system.
///
/// Pass one as `RecordingOptions.source`.
sealed class CaptureSource {
  const CaptureSource();

  /// Serializes the source for the platform channel.
  Map<String, Object?> toMap();
}

/// A whole monitor.
///
/// In a Wayland session on Linux an app cannot choose the monitor:
/// `MonitorSource()` lets the user choose it in the dialog of the system, and a
/// [monitorId] fails with `RecorderErrorCode.unsupportedPlatform`.
final class MonitorSource extends CaptureSource {
  /// `Monitor.id` of the display to record, or `null` for the primary
  /// monitor.
  final String? monitorId;

  const MonitorSource({this.monitorId});

  @override
  Map<String, Object?> toMap() => {'type': 'monitor', 'monitorId': monitorId};

  @override
  bool operator ==(Object other) => other is MonitorSource && other.monitorId == monitorId;

  @override
  int get hashCode => Object.hash(MonitorSource, monitorId);

  @override
  String toString() => 'MonitorSource(${monitorId ?? 'primary'})';
}

/// A single top-level window.
///
/// The video keeps the size the window had when recording started; if the
/// window is resized, its content is scaled to fit, with black bars. When the
/// window is closed, the recording finishes and the file is kept.
///
/// Not available in a Wayland session on Linux; use [SystemPickerSource] there.
final class WindowSource extends CaptureSource {
  /// `DesktopWindow.id` of the window to record.
  final int windowId;

  const WindowSource(this.windowId);

  @override
  Map<String, Object?> toMap() => {'type': 'window', 'windowId': windowId};

  @override
  bool operator ==(Object other) => other is WindowSource && other.windowId == windowId;

  @override
  int get hashCode => Object.hash(WindowSource, windowId);

  @override
  String toString() => 'WindowSource($windowId)';
}

/// A rectangle of one monitor.
///
/// [x] and [y] are relative to the monitor's top-left corner, and all values
/// are in physical pixels. The rectangle must lie inside the monitor.
///
/// In a Wayland session on Linux the user chooses the monitor in the dialog of
/// the system, and a [monitorId] fails with
/// `RecorderErrorCode.unsupportedPlatform`.
final class RegionSource extends CaptureSource {
  /// `Monitor.id` of the display, or `null` for the primary monitor.
  final String? monitorId;

  /// Left edge, from the monitor's left edge.
  final int x;

  /// Top edge, from the monitor's top edge.
  final int y;

  /// Width in pixels.
  final int width;

  /// Height in pixels.
  final int height;

  const RegionSource({
    this.monitorId,
    required this.x,
    required this.y,
    required this.width,
    required this.height,
  });

  @override
  Map<String, Object?> toMap() => {
        'type': 'region',
        'monitorId': monitorId,
        'x': x,
        'y': y,
        'width': width,
        'height': height,
      };

  @override
  bool operator ==(Object other) =>
      other is RegionSource &&
      other.monitorId == monitorId &&
      other.x == x &&
      other.y == y &&
      other.width == width &&
      other.height == height;

  @override
  int get hashCode => Object.hash(RegionSource, monitorId, x, y, width, height);

  @override
  String toString() => 'RegionSource(${monitorId ?? 'primary'}, ${width}x$height at ($x, $y))';
}

/// A monitor or a window that the user chooses in the dialog of the system.
///
/// Available where `RecorderCapabilities.systemPicker` is `true`: in a Wayland
/// session on Linux, where it is the only way to record a window, and on
/// macOS, where it needs no Screen Recording permission. Elsewhere it fails
/// with `RecorderErrorCode.unsupportedPlatform`.
///
/// `startRecording` completes after the user has chosen; until then the state
/// is `RecordingState.starting`. If the user closes the dialog, it fails with
/// `RecorderErrorCode.selectionCancelled`.
final class SystemPickerSource extends CaptureSource {
  /// Whether to record what the user chose the last time, without asking
  /// again.
  ///
  /// The choice is remembered on this computer, also after the app is closed;
  /// on macOS only while the app runs. The dialog still appears the first time
  /// and when the choice is not available anymore, e.g. because the window was
  /// closed. Choices made with `false` are not remembered.
  final bool reuseSelection;

  const SystemPickerSource({this.reuseSelection = false});

  @override
  Map<String, Object?> toMap() => {'type': 'systemPicker', 'reuseSelection': reuseSelection};

  @override
  bool operator ==(Object other) =>
      other is SystemPickerSource && other.reuseSelection == reuseSelection;

  @override
  int get hashCode => Object.hash(SystemPickerSource, reuseSelection);

  @override
  String toString() => 'SystemPickerSource(${reuseSelection ? 'reuse selection' : 'ask'})';
}
