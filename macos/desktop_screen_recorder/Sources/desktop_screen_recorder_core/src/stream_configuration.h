#ifndef DESKTOP_SCREEN_RECORDER_STREAM_CONFIGURATION_H_
#define DESKTOP_SCREEN_RECORDER_STREAM_CONFIGURATION_H_

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <cstdint>

#include "geometry.h"
#include "resolution_policy.h"

namespace desktop_screen_recorder {

// The size of the video for content of |source| pixels: limited by
// |resolution| (FitResolution, never scaled up) and rounded down to even
// numbers, at least 2x2. ScreenCaptureKit would scale small content up to
// any size, so the video size is always computed from the source.
VideoSize VideoSizeFor(VideoSize source, VideoResolution resolution);

// A stream of NV12 frames of |size| (BT.709 studio range: the sRGB values on
// screen go in as they are, as on Windows), at most |fps| a second, content
// scaled to fit with black bars. |source_rect| (points of the display, as
// SCStreamConfiguration.sourceRect) records only that part; CGRectNull
// records everything.
SCStreamConfiguration* MakeStreamConfiguration(VideoSize size, uint32_t fps, bool show_cursor,
                                               CGRect source_rect = CGRectNull);

// The pixel size of what |filter| captures (its content in points times its
// scale).
VideoSize FilterPixelSize(SCContentFilter* filter);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_STREAM_CONFIGURATION_H_
