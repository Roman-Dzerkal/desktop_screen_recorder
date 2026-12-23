#include "sck_screen_capture_access.h"

#import <CoreGraphics/CoreGraphics.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <utility>

namespace desktop_screen_recorder {

namespace {

// Asks ScreenCaptureKit, which fails without the permission.
void CheckWithScreenCaptureKit(IScreenCaptureAccess::Callback done) {
  [SCShareableContent
      getShareableContentWithCompletionHandler:^(SCShareableContent* content, NSError* error) {
        done(content != nil && error == nil);
      }];
}

}  // namespace

void SckScreenCaptureAccess::Check(Callback done) {
  if (CGPreflightScreenCaptureAccess()) return done(true);
  CheckWithScreenCaptureKit(std::move(done));
}

void SckScreenCaptureAccess::Request(Callback done) {
  // CGRequestScreenCaptureAccess may wait for the window server; keep it off
  // the UI thread.
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), [done = std::move(done)] {
    @autoreleasepool {
      if (CGRequestScreenCaptureAccess()) return done(true);
      CheckWithScreenCaptureKit(done);
    }
  });
}

}  // namespace desktop_screen_recorder
