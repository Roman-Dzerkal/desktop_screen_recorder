#include "bitrate_policy.h"

#include <algorithm>

namespace desktop_screen_recorder {

namespace {

struct Preset {
  uint32_t bits_per_pixel_x100;
  uint32_t min_bitrate;
  uint32_t max_bitrate;
};

Preset PresetFor(VideoQuality quality) {
  switch (quality) {
    case VideoQuality::kLow:
      return {8, 1'000'000, 20'000'000};
    case VideoQuality::kHigh:
      return {25, 3'000'000, 60'000'000};
    case VideoQuality::kMedium:
      break;
  }
  // Medium keeps the 0.1.0 bitrate: ~9 Mbit/s for 1080p30.
  return {15, 2'000'000, 40'000'000};
}

}  // namespace

std::optional<VideoQuality> ParseVideoQuality(std::string_view name) {
  if (name == "low") return VideoQuality::kLow;
  if (name == "medium") return VideoQuality::kMedium;
  if (name == "high") return VideoQuality::kHigh;
  return std::nullopt;
}

uint32_t BitrateFor(VideoQuality quality, uint32_t width, uint32_t height, uint32_t fps) {
  const Preset preset = PresetFor(quality);
  const uint64_t bitrate =
      static_cast<uint64_t>(width) * height * fps * preset.bits_per_pixel_x100 / 100;
  return static_cast<uint32_t>(
      std::clamp<uint64_t>(bitrate, preset.min_bitrate, preset.max_bitrate));
}

uint32_t AudioBitrateFor(VideoQuality quality) {
  switch (quality) {
    case VideoQuality::kLow: return 96'000;
    case VideoQuality::kMedium: return 128'000;
    case VideoQuality::kHigh: return 192'000;
  }
  return 128'000;
}

}  // namespace desktop_screen_recorder
