#include "image_encoder.h"

#include "gst_image_encoder.h"
#include "webp_image_encoder.h"

namespace desktop_screen_recorder {

std::unique_ptr<IImageEncoder> CreateImageEncoder(ImageFormat format) {
  switch (format) {
    case ImageFormat::kPng: return std::make_unique<PngImageEncoder>();
    case ImageFormat::kJpeg: return std::make_unique<JpegImageEncoder>();
    case ImageFormat::kWebp: return std::make_unique<WebpImageEncoder>();
  }
  throw RecorderErrorException(ErrorCode::kInvalidImageFormat, "Unknown image format.");
}

}  // namespace desktop_screen_recorder
