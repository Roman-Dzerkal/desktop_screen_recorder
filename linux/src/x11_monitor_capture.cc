#include "x11_monitor_capture.h"

#include <chrono>
#include <utility>

#include "cursor_overlay.h"
#include "error_from_exception.h"
#include "x11_cursor.h"
#include "x11_screen_grabber.h"

namespace desktop_screen_recorder {

namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr auto kLocateInterval = 500ms;
// A monitor can disappear for a moment while its mode changes.
constexpr auto kGoneTimeout = 1s;
// How long the monitor may be outside the screen while the desktop is
// rearranged.
constexpr auto kOffScreenTimeout = 3s;

void DrawCursorOnFrame(X11Cursor& cursor, const MonitorInfo& monitor, GstBuffer* frame) {
  std::optional<CursorImage> image = cursor.Get();
  if (!image) return;
  image->x -= monitor.x;
  image->y -= monitor.y;
  GstMapInfo map;
  if (!gst_buffer_map(frame, &map, GST_MAP_READWRITE)) return;
  DrawCursor(*image, map.data, monitor.width * 4, {monitor.width, monitor.height});
  gst_buffer_unmap(frame, &map);
}

}  // namespace

X11MonitorCapture::X11MonitorCapture(const MonitorInfo& monitor, Locator locate, uint32_t fps,
                                     bool show_cursor)
    : monitor_(monitor), locate_(std::move(locate)), fps_(fps), show_cursor_(show_cursor) {}

X11MonitorCapture::~X11MonitorCapture() { Stop(); }

void X11MonitorCapture::Start(FrameHandler on_frame, ErrorHandler on_error,
                              ClosedHandler on_closed) {
  thread_ = std::thread([this, on_frame = std::move(on_frame), on_error = std::move(on_error),
                         on_closed = std::move(on_closed)] {
    try {
      Run(on_frame, on_closed);
    } catch (...) {
      on_error(ErrorFromCurrentException(ErrorCode::kCaptureUnavailable));
    }
  });
}

void X11MonitorCapture::Stop() {
  {
    std::lock_guard lock(mutex_);
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

bool X11MonitorCapture::SleepUntil(Clock::time_point time) {
  std::unique_lock lock(mutex_);
  return !wake_.wait_until(lock, time, [this] { return stop_requested_; });
}

void X11MonitorCapture::Run(const FrameHandler& on_frame, const ClosedHandler& on_closed) {
  X11ScreenGrabber grabber;
  std::optional<X11Cursor> cursor;
  if (show_cursor_) cursor.emplace();

  const auto period = std::chrono::nanoseconds(1s) / fps_;
  MonitorInfo monitor = monitor_;
  Clock::time_point next_locate = Clock::now() + kLocateInterval;
  Clock::time_point last_frame = Clock::now();
  Clock::time_point last_seen = Clock::now();
  Clock::time_point due;
  bool first = true;
  do {
    GstBufferPtr frame = grabber.Grab(monitor.x, monitor.y, {monitor.width, monitor.height});
    const Clock::time_point now = Clock::now();
    if (frame) {
      last_frame = now;
      if (cursor) DrawCursorOnFrame(*cursor, monitor, frame.get());
      GstVideoInfo info;
      gst_video_info_set_format(&info, GST_VIDEO_FORMAT_BGRx, monitor.width, monitor.height);
      on_frame({frame.get(), info, {0, 0, monitor.width, monitor.height}});
    }
    if (!frame || now >= next_locate) {
      next_locate = now + kLocateInterval;
      if (const std::optional<MonitorInfo> current = locate_()) {
        monitor = *current;
        last_seen = now;
      } else if (now - last_seen > kGoneTimeout) {
        on_closed();
        return;
      }
    }
    if (now - last_frame > kOffScreenTimeout) {
      throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                   "The monitor could not be captured any more.");
    }

    // The recording starts with the first frame and then takes the latest
    // frame once per period. Half a period away from that moment, a little
    // jitter cannot make it miss a frame or take one twice.
    if (first) due = now - period / 2;
    first = false;
    due += period;
    if (due < now) due = now + period / 2;  // Fell behind: skip, do not catch up.
  } while (SleepUntil(due));
}

}  // namespace desktop_screen_recorder
