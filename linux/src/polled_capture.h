#ifndef DESKTOP_SCREEN_RECORDER_POLLED_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_POLLED_CAPTURE_H_

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>

#include "capture_source.h"
#include "gst_ptr.h"

namespace desktop_screen_recorder {

// Something whose picture can be copied at any time.
class IPolledSource {
 public:
  struct Picture {
    GstBufferPtr buffer;  // BGRx rows of width * 4 bytes; null if there is none now.
    VideoSize size{};
    bool closed = false;  // The source is gone for good.
  };

  virtual ~IPolledSource() = default;

  // Size of the picture when the source was created.
  virtual VideoSize size() const = 0;

  // The picture as it is now. Called on a single thread. Throws
  // RecorderErrorException.
  virtual Picture Poll() = 0;
};

// Captures a source by copying its picture |fps| times a second.
class PolledCapture final : public ICaptureSource {
 public:
  PolledCapture(std::unique_ptr<IPolledSource> source, uint32_t fps);
  ~PolledCapture() override;

  VideoSize size() const override { return size_; }
  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override;

 private:
  void Run(const FrameHandler& on_frame, const ClosedHandler& on_closed);
  // Returns false once Stop() was called.
  bool SleepUntil(std::chrono::steady_clock::time_point time);

  const std::unique_ptr<IPolledSource> source_;
  const VideoSize size_;
  const uint32_t fps_;
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_requested_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_POLLED_CAPTURE_H_
