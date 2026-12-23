#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_SYSTEM_PICKER_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_SYSTEM_PICKER_H_

#include <atomic>
#include <memory>

#include "recorder_error.h"
#include "system_picker.h"

namespace desktop_screen_recorder {
namespace test {

// What FakeSystemPicker answers; shared with the test.
struct FakePickerControl {
  SCContentFilter* choice = nil;  // nil: the user closes the dialog.
  std::atomic<int> shown{0};
  std::atomic<bool> cancelled{false};
};

class FakeSystemPicker final : public ISystemPicker {
 public:
  explicit FakeSystemPicker(std::shared_ptr<FakePickerControl> control)
      : control_(std::move(control)) {}

  SCContentFilter* Pick() override {
    ++control_->shown;
    if (control_->cancelled || !control_->choice) {
      throw RecorderErrorException(ErrorCode::kSelectionCancelled, "Closed.");
    }
    return control_->choice;
  }
  void Cancel() override { control_->cancelled = true; }

 private:
  std::shared_ptr<FakePickerControl> control_;
};

// Distinct stand-ins for filters, for code that only passes them on.
inline SCContentFilter* FakeFilter() {
  return static_cast<SCContentFilter*>([[NSObject alloc] init]);
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_SYSTEM_PICKER_H_
