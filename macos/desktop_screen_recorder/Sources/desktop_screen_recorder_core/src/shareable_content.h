#ifndef DESKTOP_SCREEN_RECORDER_SHAREABLE_CONTENT_H_
#define DESKTOP_SCREEN_RECORDER_SHAREABLE_CONTENT_H_

#import <ScreenCaptureKit/ScreenCaptureKit.h>

namespace desktop_screen_recorder {

// The displays and windows ScreenCaptureKit can capture now. Waits for the
// answer; do not call it on the main thread. Throws
// RecorderErrorException(kPermissionDenied) without the Screen Recording
// permission, kCaptureUnavailable otherwise.
SCShareableContent* GetShareableContent();

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SHAREABLE_CONTENT_H_
