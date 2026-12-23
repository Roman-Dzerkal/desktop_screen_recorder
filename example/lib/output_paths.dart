import 'dart:io';

/// Paths of new files: `<folder>/<prefix>_<timestamp>.<ext>` in the user's home
/// directory (`%USERPROFILE%` on Windows, `$HOME` elsewhere), or the temp directory if that folder does not exist.
abstract final class OutputPaths {
  /// A new video in the Videos folder (Movies on macOS).
  static String video() => _newPath(Platform.isMacOS ? 'Movies' : 'Videos', 'recording', 'mp4');

  /// A new image in the Pictures folder.
  static String image(String extension) => _newPath('Pictures', 'screenshot', extension);

  /// [path] with its extension replaced by [extension] (without the dot).
  static String withExtension(String path, String extension) {
    final dot = path.lastIndexOf('.');
    final slash = path.lastIndexOf(Platform.pathSeparator);
    final base = dot > slash ? path.substring(0, dot) : path;
    return '$base.$extension';
  }

  static String _newPath(String folder, String prefix, String extension) {
    final home = Platform.environment[Platform.isWindows ? 'USERPROFILE' : 'HOME'];
    final preferred = Directory('$home${Platform.pathSeparator}$folder');
    final directory = preferred.existsSync() ? preferred : Directory.systemTemp;
    final timestamp = DateTime.now()
        .toIso8601String()
        .split('.')
        .first
        .replaceAll(RegExp(r'[-:]'), '')
        .replaceFirst('T', '_');
    return '${directory.path}${Platform.pathSeparator}${prefix}_$timestamp.$extension';
  }
}
