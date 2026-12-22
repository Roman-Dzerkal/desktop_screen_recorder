#ifndef DESKTOP_SCREEN_RECORDER_BITRATE_POLICY_H_
#define DESKTOP_SCREEN_RECORDER_BITRATE_POLICY_H_

#include <cstdint>
#include <optional>
#include <string_view>

namespace desktop_screen_recorder {

// Mirrors VideoQuality in lib/src/enums/video_quality.dart.
enum class VideoQuality { kLow, kMedium, kHigh };

// Parses the Dart enum name ("low", "medium", "high").
std::optional<VideoQuality> ParseVideoQuality(std::string_view name);

// Target H.264 bitrate in bits per second for a video of the given size and
// frame rate. Bits per pixel grow with quality (low 0.08, medium 0.15,
// high 0.25) and each preset has its own floor and ceiling, so for any size
// low < medium < high.
uint32_t BitrateFor(VideoQuality quality, uint32_t width, uint32_t height, uint32_t fps);

// Target AAC bitrate in bits per second: 96, 128 or 192 kbit/s for low,
// medium and high (values the Windows AAC encoder accepts).
uint32_t AudioBitrateFor(VideoQuality quality);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_BITRATE_POLICY_H_
