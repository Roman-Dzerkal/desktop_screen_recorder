#ifndef DESKTOP_SCREEN_RECORDER_WEBP_IMAGE_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_WEBP_IMAGE_ENCODER_H_

#include "image_encoder.h"

namespace desktop_screen_recorder {

// Encodes lossy WebP with libwebp (Windows has no WebP encoder). WebP
// images are limited to 16383 pixels per side: larger images fail with
// kInvalidImageFormat.
class WebpImageEncoder final : public IImageEncoder {
 public:
  static constexpr uint32_t kMaxDimension = 16383;

  std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WEBP_IMAGE_ENCODER_H_
