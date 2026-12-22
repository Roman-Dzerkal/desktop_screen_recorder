/// Where a screenshot goes: a file or the clipboard.
sealed class ScreenshotDestination {
  const ScreenshotDestination();

  /// Saves the image to [path]. Its extension must match
  /// `ScreenshotOptions.format`, and its folder must exist.
  const factory ScreenshotDestination.file(String path) = FileDestination;

  /// Puts the image on the clipboard, ready to paste with Ctrl+V. It is
  /// stored as a bitmap and as PNG, the formats other apps paste; the
  /// screenshot format and quality do not apply.
  const factory ScreenshotDestination.clipboard() = ClipboardDestination;

  /// Serializes the destination for the platform channel.
  Map<String, Object?> toMap();
}

/// See [ScreenshotDestination.file].
final class FileDestination extends ScreenshotDestination {
  /// Path of the image file.
  final String path;

  const FileDestination(this.path);

  @override
  Map<String, Object?> toMap() => {'type': 'file', 'path': path};

  @override
  bool operator ==(Object other) => other is FileDestination && other.path == path;

  @override
  int get hashCode => Object.hash(FileDestination, path);

  @override
  String toString() => 'FileDestination($path)';
}

/// See [ScreenshotDestination.clipboard].
final class ClipboardDestination extends ScreenshotDestination {
  const ClipboardDestination();

  @override
  Map<String, Object?> toMap() => {'type': 'clipboard'};

  @override
  bool operator ==(Object other) => other is ClipboardDestination;

  @override
  int get hashCode => (ClipboardDestination).hashCode;

  @override
  String toString() => 'ClipboardDestination()';
}
