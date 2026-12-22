#ifndef DESKTOP_SCREEN_RECORDER_FRAME_PROCESSOR_H_
#define DESKTOP_SCREEN_RECORDER_FRAME_PROCESSOR_H_

#include <gst/gst.h>

#include "geometry.h"
#include "latest_frame_slot.h"

namespace desktop_screen_recorder {

// Turns a captured frame into a video frame: I420, BT.709 studio range, of
// the video size. Used from a single thread.
class IFrameProcessor {
 public:
  virtual ~IFrameProcessor() = default;

  // Size of the frames Process() returns; even.
  virtual VideoSize output_size() const = 0;

  // The returned frame stays valid until the next call. Throws
  // RecorderErrorException.
  virtual GstBuffer* Process(const FrameSnapshot& frame) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_FRAME_PROCESSOR_H_
