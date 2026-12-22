#ifndef DESKTOP_SCREEN_RECORDER_WGC_FRAME_GRABBER_H_
#define DESKTOP_SCREEN_RECORDER_WGC_FRAME_GRABBER_H_

#include <chrono>
#include <memory>

#include "capture_planner.h"
#include "frame_grabber.h"

namespace desktop_screen_recorder {

// Grabs one frame with Windows Graphics Capture: starts a capture, takes the
// first frame through the GPU crop/scale step, reads it back and stops.
// Not thread-safe: it shares |planner| with recordings on one thread.
class WgcFrameGrabber final : public IFrameGrabber {
 public:
  explicit WgcFrameGrabber(std::shared_ptr<CapturePlanner> planner,
                           std::chrono::milliseconds timeout = std::chrono::seconds(3));

  // kCaptureUnavailable for a minimized window or when no frame arrives in
  // time; kWindowNotFound / kMonitorNotFound when the source goes away.
  BgraImage Grab(const CaptureTarget& target, bool show_cursor,
                 VideoResolution resolution) override;

 private:
  std::shared_ptr<CapturePlanner> planner_;
  std::chrono::milliseconds timeout_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WGC_FRAME_GRABBER_H_
