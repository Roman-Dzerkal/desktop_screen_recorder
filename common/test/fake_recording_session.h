#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_RECORDING_SESSION_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_RECORDING_SESSION_H_

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include "src/recorder_controller.h"
#include "src/recording_session_interface.h"

namespace desktop_screen_recorder {
namespace test {

// Shared between a test and the fake sessions it creates.
struct FakeSessionControl {
  std::mutex mutex;
  std::optional<RecorderError> create_error;  // Thrown by the factory.
  std::optional<RecorderError> start_error;
  std::optional<RecorderError> stop_error;
  IRecordingSession::ErrorHandler on_error;  // Of the last started session.
  IRecordingSession::ClosedHandler on_source_closed;  // Of the last started session.
  RecordingSummary summary{1920, 1080, 20'000'000};
  std::atomic<int> created{0};
  std::atomic<int> stopped{0};
  std::atomic<int> paused{0};
  std::atomic<int> resumed{0};
  RecordingOptions last_options;  // Passed to the factory last time.

  // Simulates the recorded window being closed, from a background thread.
  void CloseSourceAsync() {
    IRecordingSession::ClosedHandler handler;
    {
      std::lock_guard lock(mutex);
      handler = on_source_closed;
    }
    std::thread([handler] { handler(); }).join();
  }

  // Simulates a failure while recording, from a background thread.
  void FailAsync(RecorderError error) {
    IRecordingSession::ErrorHandler handler;
    {
      std::lock_guard lock(mutex);
      handler = on_error;
    }
    std::thread([handler, error] { handler(error); }).join();
  }
};

class FakeRecordingSession final : public IRecordingSession {
 public:
  explicit FakeRecordingSession(std::shared_ptr<FakeSessionControl> control)
      : control_(std::move(control)) {
    ++control_->created;
  }

  void Start(const RecordingOptions&, ErrorHandler on_error,
             ClosedHandler on_source_closed) override {
    std::lock_guard lock(control_->mutex);
    if (control_->start_error) throw RecorderErrorException(*control_->start_error);
    control_->on_error = std::move(on_error);
    control_->on_source_closed = std::move(on_source_closed);
  }

  void Pause() override { ++control_->paused; }
  void Resume() override { ++control_->resumed; }

  RecordingSummary Stop() override {
    ++control_->stopped;
    std::lock_guard lock(control_->mutex);
    if (control_->stop_error) throw RecorderErrorException(*control_->stop_error);
    return control_->summary;
  }

 private:
  std::shared_ptr<FakeSessionControl> control_;
};

inline RecorderController::SessionFactory FakeFactory(
    std::shared_ptr<FakeSessionControl> control) {
  return [control](const RecordingOptions& options) -> std::unique_ptr<IRecordingSession> {
    {
      std::lock_guard lock(control->mutex);
      if (control->create_error) throw RecorderErrorException(*control->create_error);
      control->last_options = options;
    }
    return std::make_unique<FakeRecordingSession>(control);
  };
}

// Polls |condition| for up to two seconds.
inline bool WaitUntil(const std::function<bool()>& condition) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!condition()) {
    if (std::chrono::steady_clock::now() > deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_RECORDING_SESSION_H_
