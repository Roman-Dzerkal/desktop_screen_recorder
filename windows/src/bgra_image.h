#ifndef DESKTOP_SCREEN_RECORDER_BGRA_IMAGE_H_
#define DESKTOP_SCREEN_RECORDER_BGRA_IMAGE_H_

#include <cstdint>
#include <vector>

namespace desktop_screen_recorder {

// An opaque image in CPU memory: 32-bit BGRA, top-down rows of exactly
// width * 4 bytes, alpha always 255.
struct BgraImage {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<uint8_t> pixels;

  uint32_t stride() const { return width * 4; }
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_BGRA_IMAGE_H_
