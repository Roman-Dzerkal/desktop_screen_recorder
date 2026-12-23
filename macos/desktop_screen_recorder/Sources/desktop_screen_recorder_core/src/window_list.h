#ifndef DESKTOP_SCREEN_RECORDER_WINDOW_LIST_H_
#define DESKTOP_SCREEN_RECORDER_WINDOW_LIST_H_

#include <CoreGraphics/CoreGraphics.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "window_provider.h"

namespace desktop_screen_recorder {

// What ScreenCaptureKit tells about a window.
struct WindowCandidate {
  CGWindowID id;
  int64_t layer;  // 0 for normal app windows.
  std::string title;
  std::string process_name;
  CGRect frame;  // Global coordinates, points, title bar included.
  bool on_screen;
};

// The windows a user would pick from, like the Windows and Linux lists: layer
// 0, with a title (helper windows, menu bars and panels of apps have none)
// and a size. On-screen windows come first in |front_to_back| order, then
// the others (minimized, hidden, on another Space: macOS does not tell them
// apart), which count as minimized. Positions and sizes are points times
// |pixel_scale_at| of the window's center.
std::vector<WindowInfo> SelectWindows(const std::vector<WindowCandidate>& candidates,
                                      const std::vector<CGWindowID>& front_to_back,
                                      const std::function<double(CGPoint)>& pixel_scale_at);

// The on-screen windows, front to back (CGWindowList).
std::vector<CGWindowID> OnScreenWindowOrder();

// Whether the window server still has the window, on screen or not. Polled to
// notice a closed window.
bool IsWindowListed(CGWindowID window);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WINDOW_LIST_H_
