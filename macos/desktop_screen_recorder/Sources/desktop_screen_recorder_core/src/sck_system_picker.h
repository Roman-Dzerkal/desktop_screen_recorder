#ifndef DESKTOP_SCREEN_RECORDER_SCK_SYSTEM_PICKER_H_
#define DESKTOP_SCREEN_RECORDER_SCK_SYSTEM_PICKER_H_

#include <condition_variable>
#include <memory>
#include <mutex>

#include "system_picker.h"

@class DSRPickerObserver;

namespace desktop_screen_recorder {

// SCContentSharingPicker, for one display or one window. Works without the
// Screen Recording permission: the stream of the user's choice delivers
// frames anyway. One Pick() at a time (the controller runs one task at a
// time).
class SckSystemPicker final : public ISystemPicker {
 public:
  SckSystemPicker();
  ~SckSystemPicker() override;

  SCContentFilter* Pick() override;
  void Cancel() override;

  // Called by the observer, on any thread.
  void OnChosen(SCContentFilter* filter);
  void OnCancelled();
  void OnFailed(NSError* error);

 private:
  struct Outcome;

  void Finish(std::shared_ptr<Outcome> outcome);

  DSRPickerObserver* observer_;
  std::mutex mutex_;
  std::condition_variable answered_;
  std::shared_ptr<Outcome> outcome_;  // Set when the dialog has answered.
  bool waiting_ = false;
  bool cancelled_ = false;
};

// Whether the content of |filter| can still be captured: starts a tiny
// stream and waits up to 3 s for it. For a remembered choice, whose window
// may have closed.
bool IsFilterCapturable(SCContentFilter* filter);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_SYSTEM_PICKER_H_
