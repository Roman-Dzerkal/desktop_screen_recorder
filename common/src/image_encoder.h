#ifndef DESKTOP_SCREEN_RECORDER_IMAGE_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_IMAGE_ENCODER_H_

#include <cstdint>
#include <memory>
#include <vector>

#include "bgra_image.h"
#include "screenshot.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// Encodes an image into the bytes of an image file.
class IImageEncoder {
 public:
  virtual ~IImageEncoder() = default;

  // |quality| (1..100) applies to lossy formats only. Throws
  // RecorderErrorException (kEncoderUnavailable, kInvalidImageFormat).
  virtual std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const = 0;
};

// The encoder for |format|: WIC for PNG and JPEG, libwebp for WebP.
std::unique_ptr<IImageEncoder> CreateImageEncoder(ImageFormat format);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_IMAGE_ENCODER_H_
