#ifndef DESKTOP_SCREEN_RECORDER_X11_MONITOR_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_X11_MONITOR_CAPTURE_H_

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

#include "capture_source.h"
#include "monitor_provider.h"

namespace desktop_screen_recorder {

// Captures a monitor of the X11 display by copying it |fps| times a second.
// Follows the monitor when it moves or changes its size, and reports it as
// closed when it goes away.
class X11MonitorCapture final : public ICaptureSource {
 public:
  // Where the monitor is now; empty if it is gone. Called on the capture
  // thread; may throw RecorderErrorException.
  using Locator = std::function<std::optional<MonitorInfo>()>;

  X11MonitorCapture(const MonitorInfo& monitor, Locator locate, uint32_t fps, bool show_cursor);
  ~X11MonitorCapture() override;

  VideoSize size() const override { return {monitor_.width, monitor_.height}; }
  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override;

 private:
  void Run(const FrameHandler& on_frame, const ClosedHandler& on_closed);
  // Returns false once Stop() was called.
  bool SleepUntil(std::chrono::steady_clock::time_point time);

  const MonitorInfo monitor_;
  const Locator locate_;
  const uint32_t fps_;
  const bool show_cursor_;
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_requested_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_MONITOR_CAPTURE_H_
