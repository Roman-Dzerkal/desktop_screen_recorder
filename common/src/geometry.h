#ifndef DESKTOP_SCREEN_RECORDER_GEOMETRY_H_
#define DESKTOP_SCREEN_RECORDER_GEOMETRY_H_

#include <cstdint>

namespace desktop_screen_recorder {

struct VideoSize {
  uint32_t width;
  uint32_t height;
};

// A rectangle of a frame, in pixels.
struct FrameRect {
  uint32_t x;
  uint32_t y;
  uint32_t width;
  uint32_t height;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GEOMETRY_H_
