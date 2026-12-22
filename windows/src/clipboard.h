#ifndef DESKTOP_SCREEN_RECORDER_CLIPBOARD_H_
#define DESKTOP_SCREEN_RECORDER_CLIPBOARD_H_

#include "bgra_image.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// Puts images on the system clipboard.
class IClipboard {
 public:
  virtual ~IClipboard() = default;

  // Replaces the clipboard content with |image|. Throws
  // RecorderErrorException.
  virtual void SetImage(const BgraImage& image) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CLIPBOARD_H_
