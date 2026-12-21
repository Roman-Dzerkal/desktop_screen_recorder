/// Target quality of the encoded video.
///
/// The platform picks the bitrate from the quality preset, the video size
/// and the frame rate.
enum VideoQuality {
  /// Smaller files, visible artifacts on detailed or fast-changing content.
  low,

  /// Balanced size and quality. The default.
  medium,

  /// Larger files, best for text and fine detail.
  high,
}
