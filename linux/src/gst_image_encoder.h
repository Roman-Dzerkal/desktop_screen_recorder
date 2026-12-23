#ifndef DESKTOP_SCREEN_RECORDER_GST_IMAGE_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_GST_IMAGE_ENCODER_H_

#include "image_encoder.h"

namespace desktop_screen_recorder {

// Encode with elements of gstreamer1.0-plugins-good, which recordings need
// anyway. gdk-pixbuf would start a helper process for every image on newer
// systems (glycin).

class PngImageEncoder final : public IImageEncoder {
 public:
  std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const override;
};

class JpegImageEncoder final : public IImageEncoder {
 public:
  std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GST_IMAGE_ENCODER_H_
