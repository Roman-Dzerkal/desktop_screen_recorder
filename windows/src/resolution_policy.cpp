#include "resolution_policy.h"

#include <algorithm>

namespace desktop_screen_recorder {

namespace {

struct Limit {
  uint32_t long_side;
  uint32_t short_side;
};

Limit LimitFor(VideoResolution resolution) {
  switch (resolution) {
    case VideoResolution::kP720: return {1280, 720};
    case VideoResolution::kP1080: return {1920, 1080};
    case VideoResolution::kP1440: return {2560, 1440};
    case VideoResolution::kP2160: return {3840, 2160};
    case VideoResolution::kOriginal: break;
  }
  return {0, 0};
}

uint32_t EvenAtLeastTwo(uint64_t value) {
  return static_cast<uint32_t>(std::max<uint64_t>(2, value & ~uint64_t{1}));
}

}  // namespace

std::optional<VideoResolution> ParseVideoResolution(std::string_view name) {
  if (name == "original") return VideoResolution::kOriginal;
  if (name == "p720") return VideoResolution::kP720;
  if (name == "p1080") return VideoResolution::kP1080;
  if (name == "p1440") return VideoResolution::kP1440;
  if (name == "p2160") return VideoResolution::kP2160;
  return std::nullopt;
}

VideoSize FitResolution(uint32_t width, uint32_t height, VideoResolution resolution) {
  const Limit limit = LimitFor(resolution);
  const uint32_t long_side = std::max(width, height);
  const uint32_t short_side = std::min(width, height);
  if (limit.long_side == 0 || (long_side <= limit.long_side && short_side <= limit.short_side)) {
    return {width, height};
  }
  // Scale by the tighter of the two limits; integer math keeps it exact.
  // scale = num / den, with num/den = min(limit.long/long, limit.short/short).
  uint64_t num = limit.long_side;
  uint64_t den = long_side;
  if (uint64_t{limit.short_side} * long_side < uint64_t{limit.long_side} * short_side) {
    num = limit.short_side;
    den = short_side;
  }
  return {EvenAtLeastTwo(width * num / den), EvenAtLeastTwo(height * num / den)};
}

FrameRect FitInside(VideoSize content, VideoSize frame) {
  if (content.width == 0 || content.height == 0) return {0, 0, 0, 0};
  uint64_t width = frame.width;
  uint64_t height = uint64_t{content.height} * frame.width / content.width;
  if (height > frame.height) {
    height = frame.height;
    width = uint64_t{content.width} * frame.height / content.height;
  }
  return {static_cast<uint32_t>((frame.width - width) / 2),
          static_cast<uint32_t>((frame.height - height) / 2), static_cast<uint32_t>(width),
          static_cast<uint32_t>(height)};
}

}  // namespace desktop_screen_recorder
