#include "microphone_access.h"

#import <AVFoundation/AVFoundation.h>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

constexpr int64_t kAnswerTimeoutS = 60;

}  // namespace

void RequireMicrophoneAccess() {
  @autoreleasepool {
    AVAuthorizationStatus status = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    if (status == AVAuthorizationStatusNotDetermined) {
      __block BOOL granted = NO;
      dispatch_semaphore_t answered = dispatch_semaphore_create(0);
      [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio
                               completionHandler:^(BOOL g) {
                                 granted = g;
                                 dispatch_semaphore_signal(answered);
                               }];
      // Bounded, so that closing the app during the dialog does not hang:
      // the next recording asks again.
      if (dispatch_semaphore_wait(answered, dispatch_time(DISPATCH_TIME_NOW,
                                                          kAnswerTimeoutS * NSEC_PER_SEC)) != 0) {
        throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                     "The microphone permission dialog was not answered.");
      }
      status = granted ? AVAuthorizationStatusAuthorized : AVAuthorizationStatusDenied;
    }
    if (status != AVAuthorizationStatusAuthorized) {
      throw RecorderErrorException(
          ErrorCode::kAudioUnavailable,
          "The app may not record the microphone. Allow it in System Settings > Privacy & "
          "Security > Microphone (the app needs NSMicrophoneUsageDescription and, when "
          "sandboxed, the com.apple.security.device.audio-input entitlement).");
    }
  }
}

}  // namespace desktop_screen_recorder
