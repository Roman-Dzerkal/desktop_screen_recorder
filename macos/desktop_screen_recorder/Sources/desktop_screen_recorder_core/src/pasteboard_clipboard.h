#ifndef DESKTOP_SCREEN_RECORDER_PASTEBOARD_CLIPBOARD_H_
#define DESKTOP_SCREEN_RECORDER_PASTEBOARD_CLIPBOARD_H_

#include "clipboard.h"

namespace desktop_screen_recorder {

// Puts images on the general pasteboard as PNG and TIFF (what most Mac apps
// paste). Works from any thread.
class PasteboardClipboard final : public IClipboard {
 public:
  // Throws kFileAccessDenied if the pasteboard does not take the image.
  void SetImage(const BgraImage& image) override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PASTEBOARD_CLIPBOARD_H_
