#ifndef DESKTOP_SCREEN_RECORDER_SCREENSHOT_H_
#define DESKTOP_SCREEN_RECORDER_SCREENSHOT_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "capture_target.h"
#include "platform_types.h"
#include "resolution_policy.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// Mirrors ImageFormat in lib/src/enums/image_format.dart.
enum class ImageFormat { kPng, kJpeg, kWebp };

// Parses the Dart enum name ("png", "jpeg", "webp").
inline std::optional<ImageFormat> ParseImageFormat(std::string_view name) {
  if (name == "png") return ImageFormat::kPng;
  if (name == "jpeg") return ImageFormat::kJpeg;
  if (name == "webp") return ImageFormat::kWebp;
  return std::nullopt;
}

// Mirrors ScreenshotDestination in
// lib/src/models/screenshot_destination.dart.
struct FileDestination {
  PlatformString path;
};
// The clipboard gets the image as CF_DIB and as PNG, whatever the format.
struct ClipboardDestination {};
using ScreenshotDestination = std::variant<FileDestination, ClipboardDestination>;

struct ScreenshotRequest {
  CaptureTarget source;  // The primary monitor by default.
  ScreenshotDestination destination;
  ImageFormat format = ImageFormat::kPng;
  uint32_t quality = 90;  // 1..100, for JPEG and WebP.
  bool show_cursor = true;
  VideoResolution resolution = VideoResolution::kOriginal;
};

struct ScreenshotResult {
  std::optional<PlatformString> path;  // Empty for the clipboard.
  uint32_t width;
  uint32_t height;
};

// Takes one screenshot and delivers it to its destination.
class IScreenshotTaker {
 public:
  virtual ~IScreenshotTaker() = default;

  // Blocks until the image is written. Throws RecorderErrorException.
  virtual ScreenshotResult Take(const ScreenshotRequest& request) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCREENSHOT_H_
