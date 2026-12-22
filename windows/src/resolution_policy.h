#ifndef DESKTOP_SCREEN_RECORDER_RESOLUTION_POLICY_H_
#define DESKTOP_SCREEN_RECORDER_RESOLUTION_POLICY_H_

#include <cstdint>
#include <optional>
#include <string_view>

#include "frame_processor.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// Mirrors VideoResolution in lib/src/enums/video_resolution.dart.
enum class VideoResolution { kOriginal, kP720, kP1080, kP1440, kP2160 };

// Parses the Dart enum name ("original", "p720", ...).
std::optional<VideoResolution> ParseVideoResolution(std::string_view name);

// Size of the video for content of |width| x |height| limited by
// |resolution|. The long side is limited to 1280/1920/2560/3840 and the
// short side to 720/1080/1440/2160, keeping the aspect ratio; content is
// never scaled up. A scaled size is rounded down to even numbers (at least
// 2x2); an unscaled size is returned as is.
VideoSize FitResolution(uint32_t width, uint32_t height, VideoResolution resolution);

// Where content of |content| size goes inside a frame of |frame| size:
// scaled to fit and centered, keeping the aspect ratio (letterboxing).
FrameRect FitInside(VideoSize content, VideoSize frame);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RESOLUTION_POLICY_H_
