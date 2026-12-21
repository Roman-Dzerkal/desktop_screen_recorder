/// A display that can be recorded.
///
/// Coordinates and sizes are in physical pixels of the virtual desktop.
class Monitor {
  /// Stable identifier to pass as `RecordingOptions.monitorId`.
  ///
  /// Stays the same while the display configuration does not change. After
  /// displays are connected, disconnected or rearranged, call
  /// `DesktopScreenRecorder.getMonitors()` again.
  final String id;

  /// Human-readable name, e.g. the monitor model. May be empty.
  final String name;

  /// Left edge on the virtual desktop.
  final int x;

  /// Top edge on the virtual desktop.
  final int y;

  /// Width in pixels.
  final int width;

  /// Height in pixels.
  final int height;

  /// Whether this is the primary monitor.
  final bool isPrimary;

  const Monitor({
    required this.id,
    required this.name,
    required this.x,
    required this.y,
    required this.width,
    required this.height,
    required this.isPrimary,
  });

  /// Builds a monitor from a map returned by the native `getMonitors`.
  ///
  /// Expected keys: `id`, `name` (String), `x`, `y`, `width`, `height` (int),
  /// `isPrimary` (bool).
  factory Monitor.fromMap(Map<Object?, Object?> map) {
    return Monitor(
      id: map['id']! as String,
      name: map['name'] as String? ?? '',
      x: map['x']! as int,
      y: map['y']! as int,
      width: map['width']! as int,
      height: map['height']! as int,
      isPrimary: map['isPrimary']! as bool,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is Monitor &&
      other.id == id &&
      other.name == name &&
      other.x == x &&
      other.y == y &&
      other.width == width &&
      other.height == height &&
      other.isPrimary == isPrimary;

  @override
  int get hashCode => Object.hash(id, name, x, y, width, height, isPrimary);

  @override
  String toString() => 'Monitor($id, "$name", ${width}x$height at ($x, $y)'
      '${isPrimary ? ', primary' : ''})';
}
