/// What a recording captures: a monitor, a window or a region of a monitor.
///
/// Pass one as `RecordingOptions.source`.
sealed class CaptureSource {
  const CaptureSource();

  /// Serializes the source for the platform channel.
  Map<String, Object?> toMap();
}

/// A whole monitor.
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
