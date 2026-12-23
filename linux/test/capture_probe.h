#ifndef DESKTOP_SCREEN_RECORDER_TEST_CAPTURE_PROBE_H_
#define DESKTOP_SCREEN_RECORDER_TEST_CAPTURE_PROBE_H_

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>

#include "src/capture_source.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

inline Rgb PixelAt(GstBuffer* buffer, uint32_t width, uint32_t x, uint32_t y) {
  GstMapInfo map;
  gst_buffer_map(buffer, &map, GST_MAP_READ);
  const uint8_t* pixel = map.data + (size_t{y} * width + x) * 4;
  const Rgb color{pixel[2], pixel[1], pixel[0]};
  gst_buffer_unmap(buffer, &map);
  return color;
}

// Collects what a capture reports.
class CaptureProbe {
 public:
  explicit CaptureProbe(ICaptureSource& capture) {
    capture.Start(
        [this](const CapturedFrame& frame) {
          std::lock_guard lock(mutex_);
          ++frames_;
          size_ = {frame.content.width, frame.content.height};
          center_ = PixelAt(frame.buffer, size_.width, size_.width / 2, size_.height / 2);
          changed_.notify_all();
        },
        [this](const RecorderError& error) {
          std::lock_guard lock(mutex_);
          error_ = error;
          changed_.notify_all();
        },
        [this] {
          std::lock_guard lock(mutex_);
          closed_ = true;
          changed_.notify_all();
        });
  }

  template <typename Condition>
  bool WaitUntil(Condition condition) {
    std::unique_lock lock(mutex_);
    return changed_.wait_for(lock, std::chrono::seconds(5), [&] { return condition(*this); });
  }

  std::mutex mutex_;
  std::condition_variable changed_;
  int frames_ = 0;
  VideoSize size_{};
  Rgb center_{};
  bool closed_ = false;
  std::optional<RecorderError> error_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_CAPTURE_PROBE_H_
