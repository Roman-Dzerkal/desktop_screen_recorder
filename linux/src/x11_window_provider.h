#ifndef DESKTOP_SCREEN_RECORDER_X11_WINDOW_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_X11_WINDOW_PROVIDER_H_

#include "window_provider.h"

namespace desktop_screen_recorder {

// Lists the windows of the X11 display that a taskbar would show, on the
// current virtual desktop. Needs a window manager, as every desktop has one;
// the list is empty without it.
class X11WindowProvider final : public IWindowProvider {
 public:
  // Throws RecorderErrorException(kCaptureUnavailable) without an X server.
  std::vector<WindowInfo> List() const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_WINDOW_PROVIDER_H_
