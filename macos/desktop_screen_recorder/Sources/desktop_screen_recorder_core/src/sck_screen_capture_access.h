#ifndef DESKTOP_SCREEN_RECORDER_SCK_SCREEN_CAPTURE_ACCESS_H_
#define DESKTOP_SCREEN_RECORDER_SCK_SCREEN_CAPTURE_ACCESS_H_

#include "screen_capture_access.h"

namespace desktop_screen_recorder {

// The permission as CoreGraphics and ScreenCaptureKit see it.
// CGPreflightScreenCaptureAccess keeps saying no after the user switched the
// permission on, until the app is restarted, while ScreenCaptureKit already
// works: so a no is checked again by asking ScreenCaptureKit for the
// shareable content.
class SckScreenCaptureAccess final : public IScreenCaptureAccess {
 public:
  void Check(Callback done) override;
  void Request(Callback done) override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_SCREEN_CAPTURE_ACCESS_H_
