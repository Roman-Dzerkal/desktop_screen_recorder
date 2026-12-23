#ifndef DESKTOP_SCREEN_RECORDER_SCREEN_CAPTURE_ACCESS_H_
#define DESKTOP_SCREEN_RECORDER_SCREEN_CAPTURE_ACCESS_H_

#include <functional>

namespace desktop_screen_recorder {

// The Screen Recording permission of the app (macOS privacy settings).
class IScreenCaptureAccess {
 public:
  // Gets the answer on any thread.
  using Callback = std::function<void(bool granted)>;

  virtual ~IScreenCaptureAccess() = default;

  // Whether the app may record the screen now. Shows nothing to the user.
  virtual void Check(Callback done) = 0;

  // Like Check, but asks the user first when the app has never asked: the
  // system shows its dialog once per app. The answer is false while the
  // dialog is open; the user grants the permission in System Settings.
  virtual void Request(Callback done) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCREEN_CAPTURE_ACCESS_H_
