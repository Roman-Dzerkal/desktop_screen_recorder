#ifndef DESKTOP_SCREEN_RECORDER_IMAGE_IO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_IMAGE_IO_ENCODER_H_

#include "image_encoder.h"

namespace desktop_screen_recorder {

// PNG through ImageIO, 24-bit sRGB.
class PngImageEncoder final : public IImageEncoder {
 public:
  std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const override;
};

// JPEG through ImageIO; |quality| 1..100 is the lossy compression quality
// 0.01..1.
class JpegImageEncoder final : public IImageEncoder {
 public:
  std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_IMAGE_IO_ENCODER_H_
