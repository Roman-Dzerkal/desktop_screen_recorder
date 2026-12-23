#ifndef DESKTOP_SCREEN_RECORDER_IMAGE_CONVERTER_H_
#define DESKTOP_SCREEN_RECORDER_IMAGE_CONVERTER_H_

#include "bgra_image.h"
#include "geometry.h"
#include "latest_frame_slot.h"

namespace desktop_screen_recorder {

// The content of |frame|, scaled to |size|. Transparency is dropped. Throws
// RecorderErrorException(kCaptureUnavailable).
BgraImage ConvertToImage(const FrameSnapshot& frame, VideoSize size);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_IMAGE_CONVERTER_H_
