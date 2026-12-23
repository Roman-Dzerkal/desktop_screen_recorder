#ifndef DESKTOP_SCREEN_RECORDER_X11_MONITOR_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_X11_MONITOR_SOURCE_H_

#include <chrono>
#include <functional>
#include <optional>

#include "monitor_provider.h"
#include "polled_capture.h"
#include "x11_cursor.h"
#include "x11_grabber.h"

namespace desktop_screen_recorder {

// A monitor of the X11 display. Follows the monitor when it moves or changes
// its size, and reports it as closed when it goes away.
class X11MonitorSource final : public IPolledSource {
 public:
  // Where the monitor is now; empty if it is gone. May throw
  // RecorderErrorException.
  using Locator = std::function<std::optional<MonitorInfo>()>;

  // Throws RecorderErrorException(kCaptureUnavailable).
  X11MonitorSource(const MonitorInfo& monitor, Locator locate, bool show_cursor);

  VideoSize size() const override { return size_; }
  Picture Poll() override;

 private:
  using Clock = std::chrono::steady_clock;

  const VideoSize size_;
  const Locator locate_;
  X11Grabber grabber_;
  std::optional<X11Cursor> cursor_;
  MonitorInfo monitor_;
  Clock::time_point next_locate_;
  Clock::time_point last_picture_;
  Clock::time_point last_seen_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_MONITOR_SOURCE_H_
