#include "polled_capture.h"

#include <utility>

#include "error_from_exception.h"

namespace desktop_screen_recorder {

using Clock = std::chrono::steady_clock;

PolledCapture::PolledCapture(std::unique_ptr<IPolledSource> source, uint32_t fps)
    : source_(std::move(source)), size_(source_->size()), fps_(fps) {}

PolledCapture::~PolledCapture() { Stop(); }

void PolledCapture::Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) {
  thread_ = std::thread([this, on_frame = std::move(on_frame), on_error = std::move(on_error),
                         on_closed = std::move(on_closed)] {
    try {
      Run(on_frame, on_closed);
    } catch (...) {
      on_error(ErrorFromCurrentException(ErrorCode::kCaptureUnavailable));
    }
  });
}

void PolledCapture::Stop() {
  {
    std::lock_guard lock(mutex_);
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

bool PolledCapture::SleepUntil(Clock::time_point time) {
  std::unique_lock lock(mutex_);
  return !wake_.wait_until(lock, time, [this] { return stop_requested_; });
}

void PolledCapture::Run(const FrameHandler& on_frame, const ClosedHandler& on_closed) {
  const auto period = std::chrono::nanoseconds(std::chrono::seconds(1)) / fps_;
  Clock::time_point due;
  bool first = true;
  do {
    const IPolledSource::Picture picture = source_->Poll();
    if (picture.closed) {
      on_closed();
      return;
    }
    const Clock::time_point now = Clock::now();
    if (picture.buffer) {
      const auto [width, height] = picture.size;
      GstVideoInfo info;
      gst_video_info_set_format(&info, GST_VIDEO_FORMAT_BGRx, width, height);
      on_frame({picture.buffer.get(), info, {0, 0, width, height}});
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
