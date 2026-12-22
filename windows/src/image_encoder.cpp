#include "image_encoder.h"

#include "webp_image_encoder.h"
#include "wic_image_encoder.h"

namespace desktop_screen_recorder {

std::unique_ptr<IImageEncoder> CreateImageEncoder(ImageFormat format) {
  switch (format) {
    case ImageFormat::kPng: return WicImageEncoder::Png();
    case ImageFormat::kJpeg: return WicImageEncoder::Jpeg();
    case ImageFormat::kWebp: return std::make_unique<WebpImageEncoder>();
  }
  throw RecorderErrorException(ErrorCode::kInvalidImageFormat, "Unknown image format.");
}

}  // namespace desktop_screen_recorder
