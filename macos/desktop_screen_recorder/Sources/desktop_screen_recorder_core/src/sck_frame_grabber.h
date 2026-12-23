#ifndef DESKTOP_SCREEN_RECORDER_SCK_FRAME_GRABBER_H_
#define DESKTOP_SCREEN_RECORDER_SCK_FRAME_GRABBER_H_

#include <memory>

#include "frame_grabber.h"
#include "sck_content_planner.h"

namespace desktop_screen_recorder {

// One picture of a capture target through SCScreenshotManager, at the size
// FitResolution gives (an odd size stays), sRGB. Runs on the controller's
// executor thread.
class SckFrameGrabber final : public IFrameGrabber {
 public:
  explicit SckFrameGrabber(SckContentPlanner planner);

  // Throws what SckContentPlanner::Plan throws, and kCaptureUnavailable.
  BgraImage Grab(const CaptureTarget& target, bool show_cursor,
                 VideoResolution resolution) override;

 private:
  const SckContentPlanner planner_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_FRAME_GRABBER_H_
