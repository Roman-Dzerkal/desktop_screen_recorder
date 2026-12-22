#ifndef DESKTOP_SCREEN_RECORDER_WIN32_WINDOW_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_WIN32_WINDOW_PROVIDER_H_

#include "window_provider.h"

namespace desktop_screen_recorder {

// Lists the windows a user would pick from, like Alt+Tab does: visible,
// not cloaked (e.g. on another virtual desktop or a suspended UWP app),
// not tool windows, with a title, and not the desktop itself.
class Win32WindowProvider final : public IWindowProvider {
 public:
  std::vector<WindowInfo> List() const override;

  // Whether |window| passes the filter above.
  static bool IsCapturable(HWND window);
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WIN32_WINDOW_PROVIDER_H_
