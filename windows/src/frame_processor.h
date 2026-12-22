#ifndef DESKTOP_SCREEN_RECORDER_FRAME_PROCESSOR_H_
#define DESKTOP_SCREEN_RECORDER_FRAME_PROCESSOR_H_

#include <d3d11.h>

#include <cstdint>

#include "video_encoder.h"

namespace desktop_screen_recorder {

// A rectangle of a frame, in pixels.
struct FrameRect {
  uint32_t x;
  uint32_t y;
  uint32_t width;
  uint32_t height;
};

// Pixel format of the frames a processor returns.
// kNv12: 8-bit 4:2:0 YCbCr, BT.709 studio range (Y 16..235), what H.264
// encoders take. Its width and height are even.
enum class PixelFormat { kBgra, kNv12 };

// Turns a captured BGRA frame into a frame of the video size and format:
// crops, scales, letterboxes and converts on the GPU as needed. Used from a
// single thread.
class IFrameProcessor {
 public:
  virtual ~IFrameProcessor() = default;

  // Size of the frames Process() returns.
  virtual VideoSize output_size() const = 0;

  // Format of the frames Process() returns.
  virtual PixelFormat output_format() const = 0;

  // |content| is the valid top-left area of |frame|; it can be smaller than
  // the texture, e.g. after a captured window shrank. Returns a texture that
  // stays valid until the next call; it may be |frame| itself.
  // Throws RecorderErrorException.
  virtual ID3D11Texture2D* Process(ID3D11Texture2D* frame, VideoSize content) = 0;
};

// Passes frames through unchanged. For a full monitor at its own size.
class PassthroughProcessor final : public IFrameProcessor {
 public:
  explicit PassthroughProcessor(VideoSize size) : size_(size) {}

  VideoSize output_size() const override { return size_; }
  PixelFormat output_format() const override { return PixelFormat::kBgra; }
  ID3D11Texture2D* Process(ID3D11Texture2D* frame, VideoSize) override { return frame; }

 private:
  VideoSize size_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_FRAME_PROCESSOR_H_
