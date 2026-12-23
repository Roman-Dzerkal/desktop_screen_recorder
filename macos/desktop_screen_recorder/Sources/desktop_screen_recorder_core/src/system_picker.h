#ifndef DESKTOP_SCREEN_RECORDER_SYSTEM_PICKER_H_
#define DESKTOP_SCREEN_RECORDER_SYSTEM_PICKER_H_

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <functional>
#include <memory>
#include <mutex>

namespace desktop_screen_recorder {

// The dialog in which the user chooses a display or a window.
class ISystemPicker {
 public:
  virtual ~ISystemPicker() = default;

  // Shows the dialog and waits for the choice; not on the main thread, which
  // runs the dialog. Throws RecorderErrorException: kSelectionCancelled when
  // the user closes it or Cancel() is called, kCaptureUnavailable when it
  // cannot be shown.
  virtual SCContentFilter* Pick() = 0;

  // Ends a waiting Pick() with kSelectionCancelled, and every later one.
  // From any thread.
  virtual void Cancel() = 0;
};

// Remembers the last choice made with |reuse_selection| for as long as the
// app runs (SCContentSharingPicker does not tell what was chosen, so it
// cannot be stored). A remembered choice is used again while
// |still_capturable| says it can be captured; otherwise the dialog appears.
class RememberingPicker {
 public:
  RememberingPicker(std::unique_ptr<ISystemPicker> picker,
                    std::function<bool(SCContentFilter*)> still_capturable);

  // See ISystemPicker::Pick.
  SCContentFilter* Pick(bool reuse_selection);
  void Cancel();

 private:
  std::unique_ptr<ISystemPicker> picker_;
  std::function<bool(SCContentFilter*)> still_capturable_;
  std::mutex mutex_;
  SCContentFilter* remembered_ = nil;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SYSTEM_PICKER_H_
