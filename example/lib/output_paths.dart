import 'dart:io';

/// Paths of new files: `%USERPROFILE%\<folder>\<prefix>_<timestamp>.<ext>`,
/// or the temp directory if that folder does not exist.
abstract final class OutputPaths {
  /// A new video in the Videos folder.
  static String video() => _newPath('Videos', 'recording', 'mp4');

  /// A new image in the Pictures folder.
  static String image(String extension) => _newPath('Pictures', 'screenshot', extension);

  /// [path] with its extension replaced by [extension] (without the dot).
  static String withExtension(String path, String extension) {
    final dot = path.lastIndexOf('.');
    final slash = path.lastIndexOf(r'\');
    final base = dot > slash ? path.substring(0, dot) : path;
    return '$base.$extension';
  }

  static String _newPath(String folder, String prefix, String extension) {
    final preferred = Directory('${Platform.environment['USERPROFILE']}\\$folder');
    final directory = preferred.existsSync() ? preferred : Directory.systemTemp;
    final timestamp = DateTime.now()
        .toIso8601String()
        .split('.')
        .first
        .replaceAll(RegExp(r'[-:]'), '')
        .replaceFirst('T', '_');
    return '${directory.path}\\${prefix}_$timestamp.$extension';
  }
}
