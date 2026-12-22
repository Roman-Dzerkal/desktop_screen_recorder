#include "webp_image_encoder.h"

#include <webp/encode.h>

#include <algorithm>
#include <string>

namespace desktop_screen_recorder {

std::vector<uint8_t> WebpImageEncoder::Encode(const BgraImage& image, uint32_t quality) const {
  if (image.width > kMaxDimension || image.height > kMaxDimension) {
    throw RecorderErrorException(
        ErrorCode::kInvalidImageFormat,
        "WebP images can be at most " + std::to_string(kMaxDimension) + " pixels per side; this one is " +
            std::to_string(image.width) + "x" + std::to_string(image.height) + ".");
  }
  uint8_t* output = nullptr;
  const size_t size = WebPEncodeBGRA(image.pixels.data(), static_cast<int>(image.width),
                                     static_cast<int>(image.height),
                                     static_cast<int>(image.stride()),
                                     static_cast<float>(std::clamp<uint32_t>(quality, 1, 100)),
                                     &output);
  if (size == 0) {
    WebPFree(output);
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Could not encode the image as WebP.");
  }
  std::vector<uint8_t> bytes(output, output + size);
  WebPFree(output);
  return bytes;
}

}  // namespace desktop_screen_recorder
