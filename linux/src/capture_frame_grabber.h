#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_FRAME_GRABBER_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_FRAME_GRABBER_H_

#include <chrono>
#include <memory>

#include "capture_factory.h"
#include "frame_grabber.h"

namespace desktop_screen_recorder {

// Starts a capture, takes one frame and stops it.
class CaptureFrameGrabber final : public IFrameGrabber {
 public:
  // With |settle|, the frame is the one after which the picture has not
  // changed for that long, or the newest one after a second: the dialog of the
  // system may still be fading out.
  explicit CaptureFrameGrabber(
      std::shared_ptr<const ICaptureFactory> captures,
      std::chrono::milliseconds settle = std::chrono::milliseconds::zero(),
      std::chrono::milliseconds timeout = std::chrono::seconds(3));

  // Without a frame in time it fails with kCaptureUnavailable.
  BgraImage Grab(const CaptureTarget& target, bool show_cursor,
                 VideoResolution resolution) override;

 private:
  const std::shared_ptr<const ICaptureFactory> captures_;
  const std::chrono::milliseconds settle_;
  const std::chrono::milliseconds timeout_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_FRAME_GRABBER_H_
