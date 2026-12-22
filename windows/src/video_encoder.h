#ifndef DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_

#include <d3d11.h>

#include <cstdint>
#include <optional>
#include <string>

namespace desktop_screen_recorder {

// An AAC track next to the video. Input is 32-bit float PCM.
struct AudioStreamConfig {
  uint32_t sample_rate;  // 44100 or 48000.
  uint32_t channels;     // 1 or 2.
  uint32_t bitrate;      // 96000, 128000, 160000 or 192000.
};

struct VideoEncoderConfig {
  std::wstring output_path;
  uint32_t width;
  uint32_t height;
  uint32_t fps;
  uint32_t bitrate;  // Target bits per second; must be positive.
  std::optional<AudioStreamConfig> audio;  // No audio track if empty.
};

struct VideoSize {
  uint32_t width;
  uint32_t height;
};

// Encodes BGRA frames into a video file.
class IVideoEncoder {
 public:
  virtual ~IVideoEncoder() = default;

  // Creates the output file. Returns the actual video size, which may be
  // smaller than requested if the codec needs it (e.g. even dimensions).
  // Throws RecorderErrorException.
  virtual VideoSize Open(const VideoEncoderConfig& config) = 0;

  // Encodes a BGRA frame. Times are in 100 ns units from the start of the
  // video. Frames larger than the video size are cropped.
  // Throws RecorderErrorException.
  virtual void WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns,
                          int64_t duration_hns) = 0;

  // Completes the file. No frames can be written afterwards.
  // Throws RecorderErrorException(kFinalizationFailed).
  virtual void Finalize() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_
