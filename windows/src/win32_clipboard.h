#ifndef DESKTOP_SCREEN_RECORDER_WIN32_CLIPBOARD_H_
#define DESKTOP_SCREEN_RECORDER_WIN32_CLIPBOARD_H_

#include <memory>

#include "clipboard.h"
#include "image_encoder.h"

namespace desktop_screen_recorder {

// Puts an image on the Windows clipboard twice: as "PNG" (which browsers,
// Office and chat apps prefer) and as CF_DIB (which every app reads).
// Works from any thread: it opens the clipboard with its own hidden window.
class Win32Clipboard final : public IClipboard {
 public:
  explicit Win32Clipboard(std::unique_ptr<IImageEncoder> png);

  // kFileAccessDenied when another app keeps the clipboard open.
  void SetImage(const BgraImage& image) override;

 private:
  std::unique_ptr<IImageEncoder> png_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WIN32_CLIPBOARD_H_
