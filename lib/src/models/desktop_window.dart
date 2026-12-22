/// A top-level window that can be recorded.
///
/// Coordinates and sizes are in physical pixels of the virtual desktop.
class DesktopWindow {
  /// Identifier to pass to `WindowSource`. Valid while the window exists.
  final int id;

  /// Window title.
  final String title;

  /// File name of the owning process executable, e.g. `notepad.exe`. May be
  /// empty if the process cannot be queried.
  final String processName;

  /// Left edge on the virtual desktop.
  final int x;

  /// Top edge on the virtual desktop.
  final int y;

  /// Width in pixels.
  final int width;

  /// Height in pixels.
  final int height;

  /// Whether the window is minimized. A minimized window produces no new
  /// frames: the video repeats the last one until the window is restored.
  final bool isMinimized;

  const DesktopWindow({
    required this.id,
    required this.title,
    required this.processName,
    required this.x,
    required this.y,
    required this.width,
    required this.height,
    required this.isMinimized,
  });

  /// Builds a window from a map returned by the native `getWindows`.
  ///
  /// Expected keys: `id` (int), `title`, `processName` (String), `x`, `y`,
  /// `width`, `height` (int), `isMinimized` (bool).
  factory DesktopWindow.fromMap(Map<Object?, Object?> map) {
    return DesktopWindow(
      id: map['id']! as int,
      title: map['title'] as String? ?? '',
      processName: map['processName'] as String? ?? '',
      x: map['x']! as int,
      y: map['y']! as int,
      width: map['width']! as int,
      height: map['height']! as int,
      isMinimized: map['isMinimized'] as bool? ?? false,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is DesktopWindow &&
      other.id == id &&
      other.title == title &&
      other.processName == processName &&
      other.x == x &&
      other.y == y &&
      other.width == width &&
      other.height == height &&
      other.isMinimized == isMinimized;

  @override
  int get hashCode => Object.hash(id, title, processName, x, y, width, height, isMinimized);

  @override
  String toString() => 'DesktopWindow($id, "$title", $processName, ${width}x$height at ($x, $y)'
      '${isMinimized ? ', minimized' : ''})';
}
