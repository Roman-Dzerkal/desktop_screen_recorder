#include "capture_frame_grabber.h"

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <utility>
#include <variant>

#include "image_converter.h"

namespace desktop_screen_recorder {

namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kMaxSettleTime = std::chrono::seconds(1);

// Keeps the newest frame of a running capture.
class NewestFrame {
 public:
  void Start(ICaptureSource& capture, ErrorCode closed_code) {
    capture.Start([this](const CapturedFrame& frame) { Put(frame); },
                  [this](const RecorderError& error) { End(error); },
                  [this, closed_code] {
                    End({closed_code, "The captured source went away.", std::nullopt});
                  });
  }

  // Waits for a frame. Throws RecorderErrorException.
  void WaitForFrame(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    changed_.wait_for(lock, timeout, [this] { return frame_ || error_; });
    if (frame_) return;
    throw RecorderErrorException(error_.value_or(RecorderError{
        ErrorCode::kCaptureUnavailable, "No frame was captured in time.", std::nullopt}));
  }

  // Waits until no frame has come for |quiet|.
  void WaitForQuiet(std::chrono::milliseconds quiet) {
    std::unique_lock lock(mutex_);
    const Clock::time_point deadline = Clock::now() + kMaxSettleTime;
    while (!error_) {
      const Clock::time_point until = std::min(arrived_ + quiet, deadline);
      if (Clock::now() >= until) return;
      changed_.wait_until(lock, until);
    }
  }

  FrameSnapshot Take() {
    std::lock_guard lock(mutex_);
    return *std::exchange(frame_, std::nullopt);
  }

 private:
  void Put(const CapturedFrame& frame) {
    std::lock_guard lock(mutex_);
    frame_ = FrameSnapshot{GstBufferPtr(gst_buffer_ref(frame.buffer)), frame.info, frame.content,
                           /*sequence=*/0};
    arrived_ = Clock::now();
    changed_.notify_all();
  }

  void End(const RecorderError& error) {
    std::lock_guard lock(mutex_);
    if (!error_) error_ = error;
    changed_.notify_all();
  }

  std::mutex mutex_;
  std::condition_variable changed_;
  std::optional<FrameSnapshot> frame_;
  Clock::time_point arrived_;
  std::optional<RecorderError> error_;
};

}  // namespace

CaptureFrameGrabber::CaptureFrameGrabber(std::shared_ptr<const ICaptureFactory> captures,
                                         std::chrono::milliseconds settle,
                                         std::chrono::milliseconds timeout)
    : captures_(std::move(captures)), settle_(settle), timeout_(timeout) {}

BgraImage CaptureFrameGrabber::Grab(const CaptureTarget& target, bool show_cursor,
                                    VideoResolution resolution) {
  NewestFrame newest;  // Outlives the capture, whose handlers use it.
  const auto capture = captures_->Create(target, {show_cursor});
  newest.Start(*capture, std::holds_alternative<WindowTarget>(target)
                             ? ErrorCode::kWindowNotFound
                             : ErrorCode::kMonitorNotFound);
  newest.WaitForFrame(timeout_);
  newest.WaitForQuiet(settle_);
  capture->Stop();
  const FrameSnapshot frame = newest.Take();
  return ConvertToImage(frame,
                        FitResolution(frame.content.width, frame.content.height, resolution));
}

}  // namespace desktop_screen_recorder
