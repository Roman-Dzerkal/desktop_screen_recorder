#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_

#include <gst/video/video.h>

#include <cstdint>
#include <functional>

#include "geometry.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// A captured frame. |buffer| is borrowed for the duration of the frame
// callback; a consumer that needs the frame later takes a reference. The
// source never changes a frame it has delivered.
struct CapturedFrame {
  GstBuffer* buffer;
  GstVideoInfo info;  // Layout of |buffer|.
  FrameRect content;  // The part of the frame that shows the source.
};

// Source of screen frames (monitor, window, region...).
class ICaptureSource {
 public:
  using FrameHandler = std::function<void(const CapturedFrame&)>;
  using ErrorHandler = std::function<void(const RecorderError&)>;
  using ClosedHandler = std::function<void()>;

  virtual ~ICaptureSource() = default;

  // Size of the captured content at the time the source was created. It can
  // change later; frames then carry the new content size.
  virtual VideoSize size() const = 0;

  // Starts delivering frames. Handlers are invoked on a background thread
  // and must return quickly. |on_closed| is called at most once when the
  // captured monitor or window goes away; no frames follow. Throws
  // RecorderErrorException on failure.
  virtual void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) = 0;

  // Stops capture. After it returns no handler is invoked anymore.
  // Idempotent. Must not be called from inside a handler.
  virtual void Stop() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_
