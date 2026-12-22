#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_

#include <d3d11.h>

#include <cstdint>
#include <functional>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// A captured frame. Valid only for the duration of the frame callback:
// consumers that need the pixels later must copy |texture|.
struct CapturedFrame {
  ID3D11Texture2D* texture;  // BGRA, owned by the capture source.
  int64_t timestamp_hns;     // Monotonic system time, 100 ns units.
  uint32_t width;            // Size of the captured content, which may be
  uint32_t height;           // smaller than |texture| after a resize.
};

// Source of screen frames (monitor, window, region...).
class ICaptureSource {
 public:
  using FrameHandler = std::function<void(const CapturedFrame&)>;
  using ErrorHandler = std::function<void(const RecorderError&)>;
  using ClosedHandler = std::function<void()>;

  virtual ~ICaptureSource() = default;

  // Size of the captured content at the time the source was created. A
  // window can be resized later; frames then carry the new content size.
  virtual uint32_t width() const = 0;
  virtual uint32_t height() const = 0;

  // Starts delivering frames. Handlers are invoked on a background thread
  // and must return quickly. |on_closed| is called at most once when the
  // captured monitor or window goes away; no frames follow. If it is null,
  // that is reported to |on_error| instead. Throws RecorderErrorException on
  // failure.
  virtual void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) = 0;

  // Stops capture. After it returns no handler is invoked anymore.
  // Idempotent. Must not be called from inside a handler.
  virtual void Stop() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_SOURCE_H_
