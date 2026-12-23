#ifndef DESKTOP_SCREEN_RECORDER_PRESENCE_WATCHED_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_PRESENCE_WATCHED_CAPTURE_H_

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#include "capture_source.h"

namespace desktop_screen_recorder {

// Reports another capture source as closed when its monitor or window is
// gone, which the source itself may not notice. |is_present| is asked every
// |interval| from a thread of its own; the source counts as gone after
// |misses| answers of no in a row (a display can vanish for a moment while
// its mode changes). Whichever reports the close first wins.
class PresenceWatchedCapture final : public ICaptureSource {
 public:
  PresenceWatchedCapture(std::unique_ptr<ICaptureSource> source, std::function<bool()> is_present,
                         std::chrono::milliseconds interval = std::chrono::milliseconds(500),
                         int misses = 2);
  ~PresenceWatchedCapture() override;

  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override;

 private:
  void Watch();
  // Calls |on_closed_| once, unless the source ended otherwise.
  void Close();

  std::unique_ptr<ICaptureSource> source_;
  const std::function<bool()> is_present_;
  const std::chrono::milliseconds interval_;
  const int misses_;
  ClosedHandler on_closed_;
  std::thread watcher_;

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stopping_ = false;
  bool ended_ = false;  // Closed or failed: no more reports.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PRESENCE_WATCHED_CAPTURE_H_
