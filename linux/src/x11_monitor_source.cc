#include "x11_monitor_source.h"

#include <utility>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

using namespace std::chrono_literals;

constexpr auto kLocateInterval = 500ms;
// A monitor can disappear for a moment while its mode changes.
constexpr auto kGoneTimeout = 1s;
// How long the monitor may be outside the screen while the desktop is
// rearranged.
constexpr auto kOffScreenTimeout = 3s;

}  // namespace

X11MonitorSource::X11MonitorSource(const MonitorInfo& monitor, Locator locate, bool show_cursor)
    : size_{monitor.width, monitor.height},
      locate_(std::move(locate)),
      monitor_(monitor),
      next_locate_(Clock::now() + kLocateInterval),
      last_picture_(Clock::now()),
      last_seen_(Clock::now()) {
  if (show_cursor) cursor_.emplace();
}

IPolledSource::Picture X11MonitorSource::Poll() {
  Picture picture;
  picture.size = {monitor_.width, monitor_.height};
  picture.buffer =
      grabber_.Grab(grabber_.display().root(), monitor_.x, monitor_.y, picture.size);
  const Clock::time_point now = Clock::now();
  if (picture.buffer) {
    last_picture_ = now;
    if (cursor_) cursor_->DrawOn(picture.buffer.get(), monitor_.x, monitor_.y, picture.size);
  }
  if (!picture.buffer || now >= next_locate_) {
    next_locate_ = now + kLocateInterval;
    if (std::optional<MonitorInfo> current = locate_()) {
      monitor_ = *std::move(current);
      last_seen_ = now;
    } else if (now - last_seen_ > kGoneTimeout) {
      picture.closed = true;
    }
  }
  if (!picture.closed && now - last_picture_ > kOffScreenTimeout) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "The monitor could not be captured any more.");
  }
  return picture;
}

}  // namespace desktop_screen_recorder
