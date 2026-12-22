/// File format of a screenshot.
enum ImageFormat {
  /// Lossless PNG. The default.
  png(['.png']),

  /// Lossy JPEG; see `ScreenshotOptions.quality`.
  jpeg(['.jpg', '.jpeg']),

  /// Lossy WebP; see `ScreenshotOptions.quality`. Smaller than JPEG at the
  /// same quality.
  webp(['.webp']);

  /// File extensions accepted for this format, lowercase with the dot.
  final List<String> extensions;

  const ImageFormat(this.extensions);
}
