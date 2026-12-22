#ifndef DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_

#include <d3d11.h>

#include <cstdint>
#include <optional>
#include <string>

#include "audio_sink.h"
#include "pixel_format.h"

namespace desktop_screen_recorder {

struct VideoEncoderConfig {
  std::wstring output_path;
  uint32_t width;
  uint32_t height;
  uint32_t fps;
  uint32_t bitrate;  // Target bits per second; must be positive.
  std::optional<AudioStreamConfig> audio;  // No audio track if empty.
  PixelFormat format = PixelFormat::kBgra;  // Of the frames WriteFrame gets.
};

struct VideoSize {
  uint32_t width;
  uint32_t height;
};

// The H.264 encoder a recording really used.
struct EncoderInfo {
  bool hardware = false;
  std::wstring name;  // Friendly name of the encoder MFT; may be empty.
};

// Encodes frames (BGRA or NV12, see VideoEncoderConfig::format) into a video
// file.
class IVideoEncoder {
 public:
  virtual ~IVideoEncoder() = default;

  // Creates the output file. Returns the actual video size, which may be
  // smaller than requested if the codec needs it (e.g. even dimensions).
  // Throws RecorderErrorException.
  virtual VideoSize Open(const VideoEncoderConfig& config) = 0;

  // Encodes a frame in the configured format. Times are in 100 ns units from the start of the
  // video. Frames larger than the video size are cropped.
  // Throws RecorderErrorException.
  virtual void WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns,
                          int64_t duration_hns) = 0;

  // Completes the file. No frames can be written afterwards.
  // Throws RecorderErrorException(kFinalizationFailed).
  virtual void Finalize() = 0;

  // The encoder in use. Valid after a successful Open().
  virtual EncoderInfo info() const = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_
