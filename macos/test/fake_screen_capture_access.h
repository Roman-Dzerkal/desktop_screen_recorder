#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_SCREEN_CAPTURE_ACCESS_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_SCREEN_CAPTURE_ACCESS_H_

#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "src/screen_capture_access.h"

namespace desktop_screen_recorder {
namespace test {

// Answers |granted| from a background thread, like ScreenCaptureKit, or keeps
// the callbacks when |hold| is set.
class FakeScreenCaptureAccess final : public IScreenCaptureAccess {
 public:
  void Check(Callback done) override { Answer(std::move(done)); }

  void Request(Callback done) override {
    ++requests;
    granted = granted_after_request;
    Answer(std::move(done));
  }

  // Answers the held callbacks.
  void Release() {
    std::vector<Callback> held;
    {
      std::lock_guard lock(mutex_);
      held.swap(held_);
    }
    for (Callback& done : held) std::thread(done, granted).join();
  }

  bool granted = false;
  bool granted_after_request = true;
  bool hold = false;
  int requests = 0;

 private:
  void Answer(Callback done) {
    if (hold) {
      std::lock_guard lock(mutex_);
      held_.push_back(std::move(done));
      return;
    }
    std::thread(std::move(done), granted).join();
  }

  std::mutex mutex_;
  std::vector<Callback> held_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_SCREEN_CAPTURE_ACCESS_H_
