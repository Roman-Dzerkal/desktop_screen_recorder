#include "shareable_content.h"

#import <CoreGraphics/CoreGraphics.h>

#include "recorder_error.h"
#include "sck_capture.h"

namespace desktop_screen_recorder {

SCShareableContent* GetShareableContent() {
  __block SCShareableContent* content = nil;
  __block NSError* error = nil;
  dispatch_semaphore_t answered = dispatch_semaphore_create(0);
  // Minimized and hidden windows too: they are listed and refused later.
  [SCShareableContent getShareableContentExcludingDesktopWindows:YES
                                             onScreenWindowsOnly:NO
                                               completionHandler:^(SCShareableContent* c,
                                                                   NSError* e) {
                                                 content = c;
                                                 error = e;
                                                 dispatch_semaphore_signal(answered);
                                               }];
  if (dispatch_semaphore_wait(answered, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)) != 0) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "ScreenCaptureKit did not list the screen's content in 10 s.");
  }
  if (content) return content;
  RecorderError failure =
      SckError(error, ErrorCode::kCaptureUnavailable, "Failed to list the screen's content");
  // Whatever the error says: without the permission nothing can be captured.
  if (!CGPreflightScreenCaptureAccess() && failure.code != ErrorCode::kPermissionDenied) {
    failure.code = ErrorCode::kPermissionDenied;
    failure.message +=
        " The app has no Screen Recording permission: allow it in System Settings > Privacy & "
        "Security > Screen & System Audio Recording.";
  }
  throw RecorderErrorException(failure);
}

}  // namespace desktop_screen_recorder
