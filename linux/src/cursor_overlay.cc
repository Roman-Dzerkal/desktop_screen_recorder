#include "cursor_overlay.h"

#include <algorithm>

namespace desktop_screen_recorder {

void DrawCursor(const CursorImage& cursor, uint8_t* image, uint32_t stride, VideoSize size) {
  const int64_t left = std::max<int64_t>(cursor.x, 0);
  const int64_t top = std::max<int64_t>(cursor.y, 0);
  const int64_t right = std::min<int64_t>(int64_t{cursor.x} + cursor.width, size.width);
  const int64_t bottom = std::min<int64_t>(int64_t{cursor.y} + cursor.height, size.height);
  for (int64_t y = top; y < bottom; ++y) {
    for (int64_t x = left; x < right; ++x) {
      const uint32_t source = cursor.pixels[(y - cursor.y) * cursor.width + (x - cursor.x)];
      const uint32_t alpha = source >> 24;
      if (alpha == 0) continue;
      uint8_t* target = image + y * stride + x * 4;
      for (int channel = 0; channel < 3; ++channel) {  // B, G, R.
        const uint32_t color = (source >> (8 * channel)) & 0xFF;
        target[channel] = static_cast<uint8_t>(
            std::min<uint32_t>(255, color + (target[channel] * (255 - alpha) + 127) / 255));
      }
    }
  }
}

}  // namespace desktop_screen_recorder
