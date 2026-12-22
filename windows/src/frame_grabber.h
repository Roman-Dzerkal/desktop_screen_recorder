#ifndef DESKTOP_SCREEN_RECORDER_FRAME_GRABBER_H_
#define DESKTOP_SCREEN_RECORDER_FRAME_GRABBER_H_

#include "bgra_image.h"
#include "capture_target.h"
#include "resolution_policy.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// Captures a single frame of a target into CPU memory.
class IFrameGrabber {
 public:
  virtual ~IFrameGrabber() = default;

  // The current content of |target|, cropped for a region and scaled down
  // to |resolution|. Throws RecorderErrorException.
  virtual BgraImage Grab(const CaptureTarget& target, bool show_cursor,
                         VideoResolution resolution) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_FRAME_GRABBER_H_
