#ifndef DESKTOP_SCREEN_RECORDER_X11_WINDOW_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_X11_WINDOW_SOURCE_H_

#include <chrono>
#include <optional>

#include "platform_types.h"
#include "polled_capture.h"
#include "x11_composite.h"
#include "x11_cursor.h"
#include "x11_grabber.h"
#include "x11_window_query.h"

namespace desktop_screen_recorder {

// A window of the X11 display with its title bar, also where other windows
// cover it. There is no picture while it is minimized. Reports it as closed
// when it is destroyed.
class X11WindowSource final : public IPolledSource {
 public:
  // Throws RecorderErrorException: kWindowNotFound, or kCaptureUnavailable if
  // the window is minimized or cannot be captured.
  X11WindowSource(PlatformWindow window, bool show_cursor);
  ~X11WindowSource() override;

  VideoSize size() const override { return size_; }
  Picture Poll() override;

 private:
  using Clock = std::chrono::steady_clock;

  // Finds the frame again: a window manager that starts puts new ones around
  // all windows.
  void FollowFrame();
  // Whether the mouse is over the window and not over one that covers it.
  bool HasPointer() const;

  X11Grabber grabber_;
  const XcbDisplay& display_;
  const X11WindowQuery query_;
  const X11Composite composite_;
  xcb_window_t window_ = XCB_NONE;
  xcb_window_t frame_ = XCB_NONE;  // Redirected.
  std::optional<X11Cursor> cursor_;
  VideoSize size_{};
  Clock::time_point next_follow_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_WINDOW_SOURCE_H_
