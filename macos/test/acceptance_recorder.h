// The real controller and session factory, with blocking calls, for the
// acceptance tests.
#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_RECORDER_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_RECORDER_H_

#include <gtest/gtest.h>

#include <chrono>
#include <condition_variable>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "av_audio_device_provider.h"
#include "cg_monitor_provider.h"
#include "fake_system_picker.h"
#include "mac_audio_sources.h"
#include "recorder_controller.h"
#include "sck_session_factory.h"
#include "sck_system_picker.h"

namespace desktop_screen_recorder {
namespace test {

class Recorder {
 public:
  // The system picker is a fake that chooses |picker->choice|.
  explicit Recorder(std::shared_ptr<FakePickerControl> picker =
                        std::make_shared<FakePickerControl>())
      : controller_(
            [factory = SckSessionFactory(
                 std::make_shared<CgMonitorProvider>(),
                 std::make_shared<RememberingPicker>(std::make_unique<FakeSystemPicker>(picker),
                                                     IsFilterCapturable),
                 [](const AudioCaptureOptions& audio) {
                   return CreateMacAudioSources(audio, AvAudioDeviceProvider(),
                                                MacAudioSourceMakers());
                 })](
                const RecordingOptions& options) { return factory.Create(options); },
            [](RecordingState, const RecorderError* error) {
              if (error) ADD_FAILURE() << "async error: " << error->message;
            },
            [this](const RecordingResult& result) {
              {
                std::lock_guard lock(mutex_);
                finished_.push_back(result);
              }
              finished_changed_.notify_all();
            }) {}

  std::optional<RecorderError> Start(RecordingOptions options) {
    std::promise<std::optional<RecorderError>> done;
    controller_.Start(std::move(options),
                      [&done](std::optional<RecorderError> error) { done.set_value(error); });
    return done.get_future().get();
  }

  std::variant<RecordingResult, RecorderError> Stop() {
    std::promise<std::variant<RecordingResult, RecorderError>> done;
    controller_.Stop([&done](std::variant<RecordingResult, RecorderError> outcome) {
      done.set_value(std::move(outcome));
    });
    return done.get_future().get();
  }

  // The next finalized recording, stopped or closed; empty after |timeout|.
  std::optional<RecordingResult> WaitFinished(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    if (!finished_changed_.wait_for(lock, timeout, [this] { return !finished_.empty(); })) {
      return std::nullopt;
    }
    RecordingResult result = finished_.front();
    finished_.erase(finished_.begin());
    return result;
  }

  RecorderController& controller() { return controller_; }

 private:
  std::mutex mutex_;
  std::condition_variable finished_changed_;
  std::vector<RecordingResult> finished_;
  RecorderController controller_;  // Last: stopped first.
};

inline RecordingOptions OptionsFor(const std::string& path, uint32_t fps, bool hardware) {
  RecordingOptions options;
  options.output_path = path;
  options.fps = fps;
  options.hardware_encoder = hardware;
  return options;
}

inline void Sleep(double seconds) {
  std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_RECORDER_H_
