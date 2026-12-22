#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_AUDIO_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_AUDIO_SOURCE_H_

#include <atomic>
#include <chrono>
#include <optional>
#include <thread>
#include <vector>

#include "src/audio_source.h"
#include "src/media_clock.h"

namespace desktop_screen_recorder {
namespace test {

// Sends 10 ms packets of a constant value in real time, timestamped with
// the monotonic clock like a real device. Optionally fails on Start().
class FakeAudioSource final : public IAudioSource {
 public:
  explicit FakeAudioSource(float value = 0.5f, std::optional<RecorderError> start_error = {})
      : value_(value), start_error_(std::move(start_error)) {}
  ~FakeAudioSource() override { Stop(); }

  AudioFormat format() const override { return {48000, 2}; }

  void Start(PacketHandler on_packet, ErrorHandler) override {
    if (start_error_) throw RecorderErrorException(*start_error_);
    stop_ = false;
    thread_ = std::thread([this, on_packet = std::move(on_packet)] {
      std::vector<float> samples(480 * 2, value_);
      int64_t next = MonotonicNowHns();
      while (!stop_) {
        on_packet({samples.data(), 480, next, false});
        next += 100'000;
        while (MonotonicNowHns() < next && !stop_) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }
    });
  }

  void Stop() override {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
  }

 private:
  float value_;
  std::optional<RecorderError> start_error_;
  std::atomic<bool> stop_{false};
  std::thread thread_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_AUDIO_SOURCE_H_
