#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_

#import <CoreVideo/CoreVideo.h>

#include <functional>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// A captured frame, already of the video size and format (NV12, BT.709
// studio range): ScreenCaptureKit scales and converts in the window server.
// |pixels| is borrowed for the duration of the frame callback; a consumer
// that needs it later retains it. The source never changes a frame it has
// delivered.
struct CapturedFrame {
  CVPixelBufferRef pixels;
};

// Source of screen frames (monitor, window, region...).
class ICaptureSource {
 public:
  using FrameHandler = std::function<void(const CapturedFrame&)>;
  using ErrorHandler = std::function<void(const RecorderError&)>;
  using ClosedHandler = std::function<void()>;

  virtual ~ICaptureSource() = default;

  // Starts delivering frames. Handlers are invoked on a background thread
  // and must return quickly. |on_closed| is called at most once when the
  // captured monitor or window goes away; no frames follow. |on_error| is
  // called at most once; no frames follow either. Throws
  // RecorderErrorException on failure.
  virtual void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) = 0;

  // Stops capture. After it returns no handler is invoked anymore.
  // Idempotent. Must not be called from inside a handler.
  virtual void Stop() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_
