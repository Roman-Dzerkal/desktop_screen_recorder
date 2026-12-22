#ifndef DESKTOP_SCREEN_RECORDER_WIC_IMAGE_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_WIC_IMAGE_ENCODER_H_

#include <windows.h>

#include <memory>

#include "image_encoder.h"

namespace desktop_screen_recorder {

// Encodes PNG or JPEG (24-bit, no alpha) with the Windows Imaging Component.
// Needs COM on the calling thread.
class WicImageEncoder final : public IImageEncoder {
 public:
  static std::unique_ptr<WicImageEncoder> Png();
  // |quality| maps to the JPEG ImageQuality option (1..100 -> 0.01..1).
  static std::unique_ptr<WicImageEncoder> Jpeg();

  std::vector<uint8_t> Encode(const BgraImage& image, uint32_t quality) const override;

 private:
  WicImageEncoder(const GUID& container, bool lossy) : container_(container), lossy_(lossy) {}

  GUID container_;
  bool lossy_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WIC_IMAGE_ENCODER_H_
