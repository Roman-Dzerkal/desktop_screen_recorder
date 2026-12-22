/// A screenshot that was taken.
class Screenshot {
  /// Absolute path of the saved file, or `null` if it went to the clipboard.
  final String? path;

  /// Width of the image in pixels.
  final int width;

  /// Height of the image in pixels.
  final int height;

  const Screenshot({required this.path, required this.width, required this.height});

  /// Builds a screenshot from the map returned by the native
  /// `takeScreenshot`.
  ///
  /// Expected keys: `path` (String or null), `width`, `height` (int).
  factory Screenshot.fromMap(Map<Object?, Object?> map) {
    return Screenshot(
      path: map['path'] as String?,
      width: map['width']! as int,
      height: map['height']! as int,
    );
  }

  @override
  bool operator ==(Object other) =>
      other is Screenshot && other.path == path && other.width == width && other.height == height;

  @override
  int get hashCode => Object.hash(path, width, height);

  @override
  String toString() => 'Screenshot(${path ?? 'clipboard'}, ${width}x$height)';
}
