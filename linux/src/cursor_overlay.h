#ifndef DESKTOP_SCREEN_RECORDER_CURSOR_OVERLAY_H_
#define DESKTOP_SCREEN_RECORDER_CURSOR_OVERLAY_H_

#include <cstdint>
#include <vector>

#include "geometry.h"

namespace desktop_screen_recorder {

// A mouse cursor: rows of premultiplied ARGB pixels. |x| and |y| are where
// its top-left corner is, and may be negative.
struct CursorImage {
  int32_t x = 0;
  int32_t y = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint32_t> pixels;
};

// Draws |cursor| over a BGRx image, clipped to it. |cursor| is positioned
// relative to the image.
void DrawCursor(const CursorImage& cursor, uint8_t* image, uint32_t stride, VideoSize size);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CURSOR_OVERLAY_H_
