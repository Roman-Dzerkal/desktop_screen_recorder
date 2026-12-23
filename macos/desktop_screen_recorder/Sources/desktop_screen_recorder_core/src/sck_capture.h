#ifndef DESKTOP_SCREEN_RECORDER_SCK_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_SCK_CAPTURE_H_

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <memory>

#include "capture_source.h"

namespace desktop_screen_recorder {

// A ScreenCaptureKit stream of a content filter. The configuration decides
// the frame size, format, rate and cursor; frames without a new picture
// (idle, or a hidden window) are not delivered.
//
// The stream ends as closed when its content goes away (SCStreamError -3815)
// or the user stops it in the system's menu (-3817 or -3821), and fails
// with kPermissionDenied without the Screen Recording permission.
class SckCapture final : public ICaptureSource {
 public:
  SckCapture(SCContentFilter* filter, SCStreamConfiguration* configuration);
  ~SckCapture() override;

  SckCapture(const SckCapture&) = delete;
  SckCapture& operator=(const SckCapture&) = delete;

  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override;

  struct State;

 private:
  SCContentFilter* filter_;
  SCStreamConfiguration* configuration_;
  std::shared_ptr<State> state_;
  SCStream* stream_ = nil;
  id output_ = nil;  // Receives frames and stream errors.
  dispatch_queue_t queue_;
};

// The error for a failed ScreenCaptureKit call: kPermissionDenied when the
// user did not allow capture, else |otherwise|. The details carry the code.
RecorderError SckError(NSError* error, ErrorCode otherwise, const char* what);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_CAPTURE_H_
