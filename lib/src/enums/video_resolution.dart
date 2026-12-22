/// Upper limit for the size of the recorded video.
///
/// The captured content is scaled down on the GPU to fit the limit, keeping
/// its aspect ratio; it is never scaled up. The limit applies to the long and
/// the short side, so portrait content is limited the same way as landscape:
/// [p1080] fits 1920x1080 and 1080x1920 content unchanged.
enum VideoResolution {
  /// Keep the captured size.
  original(0, 0),

  /// At most 1280x720.
  p720(1280, 720),

  /// At most 1920x1080.
  p1080(1920, 1080),

  /// At most 2560x1440.
  p1440(2560, 1440),

  /// At most 3840x2160.
  p2160(3840, 2160);

  /// Maximum length of the long side; 0 for no limit.
  final int maxLongSide;

  /// Maximum length of the short side; 0 for no limit.
  final int maxShortSide;

  const VideoResolution(this.maxLongSide, this.maxShortSide);
}
