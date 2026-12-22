#ifndef DESKTOP_SCREEN_RECORDER_TEST_VIDEO_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_VIDEO_TEST_UTILS_H_

#include <gst/video/video.h>

#include <cstdint>
#include <string>
#include <vector>

#include "src/capture_source.h"
#include "src/gst_ptr.h"

namespace desktop_screen_recorder {
namespace test {

struct Rgb {
  int r;
  int g;
  int b;
};

// Whether all channels are within |tolerance|.
bool Near(Rgb actual, Rgb expected, int tolerance);

// A picture in I420, BT.709 studio range.
struct YuvPicture {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint8_t> luma;  // Rows of |width| bytes.
  std::vector<uint8_t> cb;    // Rows of (|width| + 1) / 2 bytes.
  std::vector<uint8_t> cr;

  // Converted with the BT.709 formula.
  Rgb At(uint32_t x, uint32_t y) const;
};

YuvPicture ReadPicture(GstBuffer* buffer, const GstVideoInfo& info);

struct DecodedFrame {
  double seconds;  // Presentation time.
  YuvPicture picture;
};

struct DecodedVideo {
  std::string codec;  // Caps name, e.g. "video/x-h264".
  uint32_t width = 0;
  uint32_t height = 0;
  double seconds = 0;  // End of the last frame.
  std::vector<DecodedFrame> frames;
};

// Decodes a whole MP4 file. Throws std::runtime_error if it is broken.
DecodedVideo DecodeMp4(const std::string& path);

// The number of video frames in an MP4 file, without decoding them.
size_t CountMp4Frames(const std::string& path);

// A BGRx frame of one color. Owns the buffer.
struct TestFrame {
  TestFrame(uint32_t width, uint32_t height, Rgb color);
  void Fill(FrameRect rect, Rgb color);
  CapturedFrame frame() const;

  GstBufferPtr buffer;
  GstVideoInfo info;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_VIDEO_TEST_UTILS_H_
