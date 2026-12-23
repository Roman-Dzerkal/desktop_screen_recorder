#ifndef DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_

#import <CoreVideo/CoreVideo.h>

#include <cstdint>
#include <optional>
#include <string>

#include "audio_sink.h"
#include "encoder_info.h"
#include "geometry.h"

namespace desktop_screen_recorder {

struct VideoEncoderConfig {
  std::string output_path;
  VideoSize size;  // Even; the size of the frames.
  uint32_t fps;
  uint32_t bitrate;  // Target bits per second; must be positive.
  // Prefer the hardware encoder; the software one if there is none.
  bool hardware = false;
  std::optional<AudioStreamConfig> audio = std::nullopt;  // An AAC track if set.
};

// Encodes NV12 frames (BT.709 studio range, see CapturedFrame) into an MP4
// file with H.264.
class IVideoEncoder {
 public:
  virtual ~IVideoEncoder() = default;

  // Creates the output file. Throws RecorderErrorException.
  virtual void Open(const VideoEncoderConfig& config) = 0;

  // Queues a frame, which is retained, not copied. Waits while the encoder
  // is behind. Times are in 100 ns units from the start of the video.
  // Throws RecorderErrorException, also for an earlier frame.
  virtual void WriteFrame(CVPixelBufferRef frame, int64_t timestamp_hns, int64_t duration_hns) = 0;

  // Completes the file. No frames can be written afterwards.
  // Throws RecorderErrorException(kFinalizationFailed).
  virtual void Finalize() = 0;

  // The encoder in use. Valid after a successful Open().
  virtual EncoderInfo info() const = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_VIDEO_ENCODER_H_
